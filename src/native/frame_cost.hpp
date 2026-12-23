#pragma once
// Where a frame's graphics-card time goes, for the panel (Frame Time Breakdown, the Diagnostics page): our queue's share.
// The helper times its own passes (look_protocol.hpp, cost_ticks). Only while the panel shows it, and then one frame in
// `every`: two timestamps a submission (a flat frame has two), read back once that frame is done, never waited for.
#include <Windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <atomic>
#include <cstdint>

namespace xi12::native {
inline std::atomic<bool> frame_cost_wanted{false};   // set by the panel each frame

class FrameCost {
public:
    static constexpr unsigned every = 8, slots = 4, most = 16;   // most: submissions timed a frame (a frame with more is left out)
    void set_every(unsigned n) { every_ = n ? n : every; }
    bool ready() const { return timed_ != 0; }
    void poll(uint64_t completed) {
        if (completed == UINT64_MAX) return;
        for (Slot &s : slots_)
            if (s.fence && s.fence <= completed) read(s);
    }
    // After a frame's Present: the next one starts.
    void next_frame(ID3D12Device *dev, ID3D12CommandQueue *queue, uint64_t completed) {
        timing_ = begun_ = false;
        if (!frame_cost_wanted.load(std::memory_order_relaxed) || completed == UINT64_MAX) { frames_ = 0; return; }   // (UINT64_MAX: a lost card)
        ++frames_;
        poll(completed);
        if (++cadence_ < every_ || failed_) return;
        cadence_ = 0;
        if (!heap_ && !make(dev, queue)) { failed_ = true; return; }
        slot_ = (slot_ + 1) % slots;
        if (slots_[slot_].fence) return;
        slots_[slot_].pairs = 0;
        timing_ = true;
    }
    bool timing() const { return timing_; }
    bool begun() const { return begun_; }
    // First on the list that runs first in a submission, and last on the one that runs last.
    void begin(ID3D12GraphicsCommandList *list) {
        if (slots_[slot_].pairs == most) { timing_ = false; return; }
        stamp(list, 0);
        begun_ = true;
    }
    void end(ID3D12GraphicsCommandList *list) {
        stamp(list, 1);
        ++slots_[slot_].pairs;
        begun_ = false;
    }
    // In place of end() for the frame's last submission, which signals `fence`.
    void finish(ID3D12GraphicsCommandList *list, uint64_t fence) {
        if (begun_) end(list);
        timing_ = false;
        Slot &s = slots_[slot_];
        if (!s.pairs) return;
        const UINT first = slot_ * 2 * most;
        list->ResolveQueryData(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first, s.pairs * 2, back_.Get(), UINT64(first) * 8);
        s.fence = fence;
    }
    // Around the processor's waits for the card (Renderer::wait): where it waits, the card is what holds the frame rate.
    struct Wait {
        FrameCost &cost;
        LARGE_INTEGER from{};
        explicit Wait(FrameCost &c) : cost(c) { if (frame_cost_wanted.load(std::memory_order_relaxed)) QueryPerformanceCounter(&from); }
        ~Wait() {
            if (!from.QuadPart) return;
            LARGE_INTEGER to, f;
            QueryPerformanceCounter(&to), QueryPerformanceFrequency(&f);
            cost.waited_ += double(to.QuadPart - from.QuadPart) * 1000 / double(f.QuadPart);
        }
    };
    // Since the last call: the frames drawn, the timed ones' mean milliseconds (0: none timed) and all the waits'.
    void take(unsigned &frames, double &ms, double &waited) {
        frames = frames_, ms = timed_ ? sum_ / timed_ : 0, waited = frames_ ? waited_ / frames_ : 0;
        frames_ = timed_ = 0, sum_ = waited_ = 0;
    }

private:
    struct Slot { uint64_t fence = 0; unsigned pairs = 0; };   // fence: to be read once it is passed
    void stamp(ID3D12GraphicsCommandList *list, unsigned end) {
        list->EndQuery(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (slot_ * most + slots_[slot_].pairs) * 2 + end);
    }
    void read(Slot &s) {
        const uint64_t *t = ticks_ + size_t(&s - slots_) * 2 * most;
        uint64_t sum = 0;
        for (unsigned i = 0; i < s.pairs; ++i)
            if (t[2 * i + 1] > t[2 * i]) sum += t[2 * i + 1] - t[2 * i];
        sum_ += double(sum) * 1000 / double(frequency_), ++timed_;
        s.fence = 0;
    }
    bool make(ID3D12Device *dev, ID3D12CommandQueue *queue) {
        const D3D12_QUERY_HEAP_DESC q{ D3D12_QUERY_HEAP_TYPE_TIMESTAMP, slots * 2 * most, 0 };
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, bd.Width = UINT64(q.Count) * 8, bd.Height = 1, bd.DepthOrArraySize = 1, bd.MipLevels = 1;
        bd.SampleDesc.Count = 1, bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        void *p = nullptr;
        if (FAILED(queue->GetTimestampFrequency(&frequency_)) || !frequency_ || FAILED(dev->CreateQueryHeap(&q, IID_PPV_ARGS(&heap_))) ||
            FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&back_))) ||
            FAILED(back_->Map(0, nullptr, &p))) { heap_.Reset(); back_.Reset(); return false; }
        ticks_ = static_cast<const uint64_t *>(p);   // (mapped for good)
        return true;
    }
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap_;
    Microsoft::WRL::ComPtr<ID3D12Resource> back_;
    const uint64_t *ticks_ = nullptr;
    Slot slots_[slots];
    UINT64 frequency_ = 0;
    unsigned cadence_ = 0, every_ = every, slot_ = 0, frames_ = 0, timed_ = 0;
    double sum_ = 0, waited_ = 0;
    bool timing_ = false, begun_ = false, failed_ = false;
};
}
