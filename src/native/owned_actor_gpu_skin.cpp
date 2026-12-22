#include "owned_actor_gpu_skin.hpp"
#include "pipeline.hpp"
#include "xi.hpp"
#include "kGpuSkinCs.h"   // owned_actor_gpu_skin.hlsl, compiled by the build (src/d3d8/CMakeLists.txt)
#include <cmath>

namespace xi12::native {
using Microsoft::WRL::ComPtr;
namespace {
struct Work { UINT source,a,b,kind,position,normal; };
bool buffer(Renderer &r,UINT bytes,D3D12_HEAP_TYPE heap_type,D3D12_RESOURCE_STATES state,
    D3D12_RESOURCE_FLAGS flags,ComPtr<ID3D12Resource> &result) {
    D3D12_HEAP_PROPERTIES heap{};heap.Type=heap_type;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=1;desc.MipLevels=1;
    desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;desc.Flags=flags;
    return SUCCEEDED(r.dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,IID_PPV_ARGS(&result)));
}
}
OwnedActorGpuMesh::~OwnedActorGpuMesh() { if(bind) renderer->release_later(bind.Detach()); }
void OwnedActorGpuOutput::reset() {
    if(buffer) renderer->release_later(buffer.Detach());
    mesh.reset();state=D3D12_RESOURCE_STATE_COMMON;
}
OwnedActorGpuSkin::~OwnedActorGpuSkin() {
    if(pipeline_)r_->release_later(pipeline_.Detach());
    if(root_)r_->release_later(root_.Detach());
}
bool OwnedActorGpuSkin::init(Renderer &renderer) {
    r_=&renderer;
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    if(FAILED(r_->dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS,&options,sizeof options)) || !options.DoublePrecisionFloatShaderOps) {
        log("native: owned GPU skin unavailable (double precision shader operations)");return false;
    }
    ComPtr<ID3DBlob> signature;
    D3D12_ROOT_PARAMETER params[5]{};
    params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[0].Constants.Num32BitValues=1;
    for(UINT i=1;i<=3;++i){params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[i].Descriptor.ShaderRegister=i-1;}
    params[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
    D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=5;desc.pParameters=params;
    if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&signature,nullptr)) ||
        FAILED(r_->dev->CreateRootSignature(0,signature->GetBufferPointer(),signature->GetBufferSize(),IID_PPV_ARGS(&root_))))return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline{};pipeline.pRootSignature=root_.Get();pipeline.CS={kGpuSkinCs,sizeof kGpuSkinCs};
    if(FAILED(r_->dev->CreateComputePipelineState(&pipeline,IID_PPV_ARGS(&pipeline_))))return false;
    log("native: owned GPU skin enabled (packed FP64 body deformation; CPU cloth unchanged)");return true;
}
bool OwnedActorGpuSkin::upload_mesh(OwnedActorAssets &assets) {
    auto mesh=std::make_shared<OwnedActorGpuMesh>();mesh->renderer=r_;mesh->ranges.resize(assets.parts.size());
    std::vector<uint8_t> data;std::vector<Work> work;
    uint64_t output_bytes=0;
    for(size_t p=0;p<assets.parts.size();++p) {
        const auto &part=assets.parts[p];const auto source_base=data.size();
#ifdef XI12_SCENE_DEBUG
        ++mesh->parts;mesh->cloth_parts+=bool(part.cloth);mesh->mirrored_parts+=part.mirrors>1;
        if(part.mirrors>1)mesh->mirrored_vertices+=part.vertices;
#endif
        if(!part.cloth)for(unsigned m=0;m<part.mirrors;++m) {
            const auto &source=part.source.streams[m];const auto at=data.size();data.resize(at+source.size()*4);
            memcpy(data.data()+at,source.data(),source.size()*4);
        }
        for(unsigned m=0;m<part.mirrors;++m) {
            const uint64_t bytes=uint64_t(part.vertices)*12;
            if(output_bytes+bytes*2>UINT_MAX || data.size()>UINT_MAX)return false;
            auto &range=mesh->ranges[p][m];range={UINT(output_bytes),UINT(output_bytes+bytes),UINT(bytes)};
            output_bytes+=bytes*2;
            if(part.cloth)mesh->cloth_bytes+=UINT(bytes*2);
            else for(unsigned v=0;v<part.vertices;++v) {
                const auto &w=part.work[size_t(m)*part.vertices+v];
                work.push_back({UINT(source_base+w[0]),w[1],w[2],w[3],range.position+v*12,range.normal+v*12});
            }
        }
    }
    if(!output_bytes || work.size()>UINT_MAX || data.size()+work.size()*sizeof(Work)+16>UINT_MAX)return false;
    mesh->bytes=UINT(output_bytes);mesh->work_offset=UINT((data.size()+15)&~size_t(15));mesh->work_count=UINT(work.size());
    data.resize(mesh->work_offset+work.size()*sizeof(Work));
    if(!work.empty())memcpy(data.data()+mesh->work_offset,work.data(),work.size()*sizeof(Work));
    // An all-cloth body has no compute input. It still uses the identical retained output/copy route.
    if(!data.empty()) {
#ifdef XI12_SCENE_DEBUG
        mesh->static_bytes=UINT(data.size());
#endif
        if(!buffer(*r_,UINT(data.size()),D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_FLAG_NONE,mesh->bind))return false;
        auto state=D3D12_RESOURCE_STATE_COMMON;r_->transition(mesh->bind.Get(),state,D3D12_RESOURCE_STATE_COPY_DEST);
        const auto upload=r_->upload(data.size(),16);if(!upload.cpu)return false;
        r_->ensure_open();   // (a full upload ring ends the list)
        memcpy(upload.cpu,data.data(),data.size());r_->list->CopyBufferRegion(mesh->bind.Get(),0,upload.res,upload.offset,data.size());
        r_->transition(mesh->bind.Get(),state,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    }
    assets.gpu_mesh=std::move(mesh);return true;
}
bool OwnedActorGpuSkin::deform(Device &device,OwnedActorAssets &assets,const OwnedActorDeformation &deformation,OwnedActorGpuOutput &output) {
    if(!deformation.gpu_pose)return false;
    if(!assets.gpu_mesh && !upload_mesh(assets))return false;
    const auto &mesh=*assets.gpu_mesh;
    if(output.mesh!=assets.gpu_mesh) {
        ComPtr<ID3D12Resource> resource;
        if(!buffer(*r_,mesh.bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,resource))return false;
        output.reset();output.renderer=r_;output.mesh=assets.gpu_mesh;output.buffer=std::move(resource);
    }
    r_->ensure_open();
    if(mesh.cloth_bytes) {
        r_->transition(output.buffer.Get(),output.state,D3D12_RESOURCE_STATE_COPY_DEST);
        const auto upload=r_->upload(mesh.cloth_bytes,16);if(!upload.cpu)return false;
        r_->ensure_open();   // (as in upload_mesh)
        UINT offset=0;
        for(size_t p=0;p<assets.parts.size();++p)if(assets.parts[p].cloth)for(unsigned m=0;m<assets.parts[p].mirrors;++m) {
            const auto &range=mesh.ranges[p][m];const auto &part=deformation.parts[p];
            memcpy(upload.cpu+offset,part.positions[m].data(),range.bytes);
            r_->list->CopyBufferRegion(output.buffer.Get(),range.position,upload.res,upload.offset+offset,range.bytes);offset+=range.bytes;
            memcpy(upload.cpu+offset,part.normals[m].data(),range.bytes);
            r_->list->CopyBufferRegion(output.buffer.Get(),range.normal,upload.res,upload.offset+offset,range.bytes);offset+=range.bytes;
        }
    }
    if(mesh.work_count) {
        // Allocate transient data after any transition/submission. All owned-view draws use this direct queue.
        r_->transition(output.buffer.Get(),output.state,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        const auto &matrices=deformation.gpu_pose->matrices;const auto palette=r_->upload(matrices.size()*sizeof(float),16);
        if(!palette.cpu)return false;
        memcpy(palette.cpu,matrices.data(),matrices.size()*sizeof(float));
        auto *list=r_->list;list->SetPipelineState(pipeline_.Get());list->SetComputeRootSignature(root_.Get());
        list->SetComputeRoot32BitConstant(0,mesh.work_count,0);
        list->SetComputeRootShaderResourceView(1,mesh.bind->GetGPUVirtualAddress());
        list->SetComputeRootShaderResourceView(2,palette.gpu);
        list->SetComputeRootShaderResourceView(3,mesh.bind->GetGPUVirtualAddress()+mesh.work_offset);
        list->SetComputeRootUnorderedAccessView(4,output.buffer->GetGPUVirtualAddress());
        list->Dispatch((mesh.work_count+63)/64,1,1);
#ifdef XI12_SCENE_DEBUG
        ++output.dispatches;output.palette_bytes+=matrices.size()*sizeof(float);
#endif
        invalidate_actor_pipeline(&device);
    }
    r_->transition(output.buffer.Get(),output.state,D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
#ifdef XI12_SCENE_DEBUG
    ++output.publications;output.frame=deformation.frame;output.pose_tick=deformation.pose_tick;
#endif
    return true;
}
#ifdef XI12_SCENE_DEBUG
void OwnedActorGpuSkin::audit(OwnedActorGpuOutput &output,const OwnedActorAssets &assets,const OwnedActorDeformation &deformation) {
    auto &a=output.audit;const auto requests=a.requests+1;a={};a.requests=requests;
    a.frame=deformation.frame;a.pose_tick=deformation.pose_tick;
    const auto reference=deform_owned_actor(assets,*deformation.gpu_pose);if(!reference)return;
    ComPtr<ID3D12Resource> readback;
    if(!buffer(*r_,output.mesh->bytes,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE,readback))return;
    r_->ensure_open();r_->transition(output.buffer.Get(),output.state,D3D12_RESOURCE_STATE_COPY_SOURCE);
    r_->list->CopyBufferRegion(readback.Get(),0,output.buffer.Get(),0,output.mesh->bytes);
    r_->transition(output.buffer.Get(),output.state,D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
    r_->wait(r_->submit());
    // The caller's independent-view draw binds its root signature before its lazy bind_targets() reopen.
    r_->ensure_open();
    void *mapped=nullptr;D3D12_RANGE range{0,output.mesh->bytes};
    if(FAILED(readback->Map(0,&range,&mapped)))return;
    const auto *data=static_cast<const uint8_t *>(mapped);
    for(size_t p=0;p<assets.parts.size();++p)for(unsigned m=0;m<assets.parts[p].mirrors;++m) {
        const bool cloth=bool(assets.parts[p].cloth);const auto &part=cloth?deformation.parts[p]:reference->parts[p];
        const auto &layout=output.mesh->ranges[p][m];
        const auto *position=reinterpret_cast<const float *>(data+layout.position),*normal=reinterpret_cast<const float *>(data+layout.normal);
        for(unsigned v=0;v<assets.parts[p].vertices;++v) {
            double square=0,worst_normal=0;bool nonfinite=false;
            for(unsigned c=0;c<3;++c) {
                const auto compare=[&](float gpu,float cpu,double &error) {
                    if(std::isfinite(gpu) && std::isfinite(cpu)){error=std::abs(double(gpu)-cpu);return;}
                    nonfinite=true;
                    if(!(std::isnan(gpu)&&std::isnan(cpu)) && gpu!=cpu)++a.nonfinite_mismatch;
                    error=0;
                };
                double error;compare(position[v*3+c],part.positions[m][v*3+c],error);square+=error*error;
                compare(normal[v*3+c],part.normals[m][v*3+c],error);worst_normal=(std::max)(worst_normal,error);
            }
            const double cm=std::sqrt(square)*100;
            ++a.vertices;a.cloth_vertices+=cloth;a.nonfinite+=nonfinite;
            a.position_over+=cm>0.01;a.normal_over+=worst_normal>1e-5;
            a.max_position_cm=(std::max)(a.max_position_cm,cm);a.max_normal_error=(std::max)(a.max_normal_error,worst_normal);
        }
    }
    D3D12_RANGE written{0,0};readback->Unmap(0,&written);a.ready=true;
    log("native: GPU skin audit frame=%llu pose=%llu vertices=%llu cloth=%llu max_position_cm=%.9g max_normal=%.9g position_over=%llu normal_over=%llu nonfinite=%llu mismatch=%llu",
        a.frame,a.pose_tick,a.vertices,a.cloth_vertices,a.max_position_cm,a.max_normal_error,a.position_over,a.normal_over,a.nonfinite,a.nonfinite_mismatch);
}
void OwnedActorGpuOutput::dump(FILE *file) const {
    const auto &a=audit;
    fprintf(file,",\"gpu_skin\":{\"enabled\":%s,\"publications\":%llu,\"dispatches\":%llu,\"palette_bytes\":%llu,\"frame\":%llu,\"pose_tick\":%llu,\"output_gpu_address\":%llu,\"work_vertices\":%u,\"output_bytes\":%u,\"cloth_bytes\":%u,\"static_uploads\":%u,\"static_bytes\":%u,\"static_gpu_address\":%llu,\"parts\":%u,\"cloth_parts\":%u,\"mirrored_parts\":%u,\"mirrored_vertices\":%u,\"audit\":{\"requests\":%llu,\"ready\":%s,\"frame\":%llu,\"pose_tick\":%llu,\"vertices\":%llu,\"cloth_vertices\":%llu,\"noncloth_vertices\":%llu,\"max_position_cm\":%.12g,\"max_normal_error\":%.12g,\"position_over\":%llu,\"normal_over\":%llu,\"nonfinite\":%llu,\"nonfinite_mismatch\":%llu}}",
        mesh?"true":"false",publications,dispatches,palette_bytes,frame,pose_tick,buffer?buffer->GetGPUVirtualAddress():0,mesh?mesh->work_count:0,mesh?mesh->bytes:0,mesh?mesh->cloth_bytes:0,
        mesh&&mesh->bind?1u:0u,mesh?mesh->static_bytes:0,mesh&&mesh->bind?mesh->bind->GetGPUVirtualAddress():0,
        mesh?mesh->parts:0,mesh?mesh->cloth_parts:0,mesh?mesh->mirrored_parts:0,mesh?mesh->mirrored_vertices:0,
        a.requests,a.ready?"true":"false",a.frame,a.pose_tick,a.vertices,a.cloth_vertices,a.vertices-a.cloth_vertices,a.max_position_cm,a.max_normal_error,a.position_over,a.normal_over,a.nonfinite,a.nonfinite_mismatch);
}
#endif
}
