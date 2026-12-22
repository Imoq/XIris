// A real depth surface on WARP. Replay identical full clears, then change
// the value and invalidate the proof on a simulated external write.
// The fixture's immediate fence wait is never used in the game.
static int check_depth(ID3D12Device *device,TestQueue &q,bool packed) {
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.NumDescriptors=1;
    heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    ComPtr<ID3D12DescriptorHeap> views;
    REQUIRE(SUCCEEDED(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&views))));
    auto dsv=views->GetCPUDescriptorHandleForHeapStart();
    D3D12_HEAP_PROPERTIES props{};
    props.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC tex{};
    tex.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex.Format=packed ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_D32_FLOAT;
    tex.Width=16; tex.Height=16; tex.DepthOrArraySize=tex.MipLevels=1;
    tex.SampleDesc.Count=1;
    tex.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    ComPtr<ID3D12Resource> surface,read;
    REQUIRE(SUCCEEDED(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&tex,
        D3D12_RESOURCE_STATE_DEPTH_WRITE,nullptr,IID_PPV_ARGS(&surface))));
    D3D12_DEPTH_STENCIL_VIEW_DESC view{};
    view.Format=packed ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_D32_FLOAT;
    view.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
    device->CreateDepthStencilView(surface.Get(),&view,dsv);
    D3D12_TEXTURE_COPY_LOCATION dst{},src{};
    src.pResource=surface.Get();
    src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    UINT64 bytes=0;
    device->GetCopyableFootprints(&tex,0,1,0,&dst.PlacedFootprint,nullptr,nullptr,&bytes);
    D3D12_RESOURCE_DESC buf{};
    buf.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    buf.Width=bytes; buf.Height=buf.DepthOrArraySize=buf.MipLevels=1;
    buf.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    buf.SampleDesc.Count=1; props.Type=D3D12_HEAP_TYPE_READBACK;
    REQUIRE(SUCCEEDED(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&buf,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&read))));
    dst.pResource=read.Get();
    auto begin=[&] { return SUCCEEDED(q.allocator->Reset()) && SUCCEEDED(q.list->Reset(q.allocator.Get(),nullptr)); };
    auto flush=[&] {
        if (FAILED(q.list->Close())) return false;
        ID3D12CommandList *lists[]={q.list.Get()};
        q.queue->ExecuteCommandLists(1,lists);
        ++q.stats_submits;
        return SUCCEEDED(q.queue->Signal(q.fence_.Get(),q.stats_submits)) &&
               SUCCEEDED(q.fence_->SetEventOnCompletion(q.stats_submits,nullptr));
    };
    auto verify=[&](float expected) -> int {
        REQUIRE(begin());
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource=surface.Get();
        barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_DEPTH_WRITE;
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_SOURCE;
        q.list->ResourceBarrier(1,&barrier);
        q.list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        q.list->ResourceBarrier(1,&barrier);
        REQUIRE(flush());
        void *data=nullptr;
        REQUIRE(SUCCEEDED(read->Map(0,nullptr,&data)) && data);
        bool ok=true;
        for (unsigned y=0;y<16;++y) {
            const auto row=static_cast<const char *>(data)+y*dst.PlacedFootprint.Footprint.RowPitch;
            for (unsigned x=0;x<16;++x) {
                if (packed) {
                    uint32_t raw{};
                    std::memcpy(&raw,row+4*x,4);
                    const int diff=int(raw&0x00ffffffu)-int(double(expected)*16777215.+.5);
                    ok=ok && diff>=-1 && diff<=1; // one UNORM rounding unit
                } else {
                    float z{};
                    std::memcpy(&z,row+4*x,4);
                    ok=ok && z==expected;
                }
            }
        }
        const D3D12_RANGE none{};
        read->Unmap(0,&none);
        REQUIRE(ok);
        return 0;
    };
    BackgroundClearProof proof;
    unsigned writes=0,omitted=0;
    for (unsigned step=0;step<3;++step) {
        const float z=step==0 ? 1.f : .25f;
        if(step==2) {
            REQUIRE(begin());
            q.list->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,.75f,0,0,nullptr);
            REQUIRE(flush() && verify(.75f)==0);
            proof.invalidate();
        }
        for (unsigned n=0;n<29;++n) {
            const BackgroundWindowClear key{2u,0u,0u,z,0,0,16,16};
            if (proof.reuse(key,step==2 ? 2 : 1,true)) { ++omitted; continue; }
            REQUIRE(begin());
            q.list->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,z,0,0,nullptr);
            REQUIRE(flush());
            proof.record(key,step==2 ? 2 : 1);
            ++writes;
        }
        REQUIRE(verify(z)==0);
    }
    REQUIRE(writes==3 && omitted==84);
    std::printf("PASS WARP %s: 87 requested full clears, 3 writes, 84 identical clears omitted. Four 16x16 depth readbacks match including changed and invalidated depth.\n",packed?"D24S8":"D32");
    return 0;
}
