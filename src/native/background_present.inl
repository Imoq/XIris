        // Never discard an open command list, transfer or pending signal.
        // An idle logical update advances frame accounting without creating
        // a synthetic command list, timestamp span or fence value.
        unsigned present_background() {
            // The mask is also the decision. Never report an empty queue
            // when a resource, signal, timing span or existing list needs it.
            const unsigned mask = unsigned(open_) | (unsigned(pre_open_)<<1) | (unsigned(eye_open_)<<2) |
                (unsigned(!pre_blocks_.empty())<<3) | (unsigned(!signal_after_.empty())<<4) |
                (unsigned(handoffs_!=0)<<5) | (unsigned(eye_commands!=0)<<6) | (unsigned(frame_cost.timing())<<7) |
                (unsigned(frame_times && frame_times->gpu() && !frame_times->gpu_unbegun())<<8);
            if (mask) {
                present_shown([](uint64_t){});
                return mask;
            }
            const auto completed=fence_->GetCompletedValue();
            if (completed==UINT64_MAX && !lost_) check_removed(DXGI_ERROR_DEVICE_REMOVED,"background");
            if (!lost_) retire();
            if (frame_times) {
                frame_times->gpu_collect(completed);
                frame_times->submitted(frame,stats_readback_waits,stats_readback_us,stats_submits);
            }
            frame_end();
            return 0;
        }
