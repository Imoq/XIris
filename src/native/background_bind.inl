// Included inside Device, only after argument checks and state-block recording.
// A repeated internal buffer holds a live reference. Its AddRef/Release pair
// would only change the count by +1 and -1. Keep the dirty bits even here:
// the buffer may have been updated since it was bound.
bool early_repeated_buffer() {
    auto &f = early_.frame;
    if (early_cycle != &f || !f.skip || !f.reuse_actor_work) return false;
    ++f.saved_binds;
    return true;
}
void apply_stream_binding(UINT n, VertexBuffer8 *v, UINT stride) {
    auto &s = streams_[n];
    const bool changed = s.vb != v || s.stride != stride;
    if (changed) flush_ui();
    if (changed || !v || !early_repeated_buffer()) {
        if (v) v->AddRef();
        if (s.vb) s.vb->Release();
        s = {v, stride};
    }
    dirty_ |= DIRTY_STREAMS;
}
void apply_index_binding(IndexBuffer8 *i, UINT base) {
    if (ib_ != i || base_vertex_ != base || !i || !early_repeated_buffer()) {
        if (i) i->AddRef();
        if (ib_) ib_->Release();
        ib_ = i;
        base_vertex_ = base;
    }
    dirty_ |= DIRTY_INDICES;
}
