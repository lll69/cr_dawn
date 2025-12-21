// Copyright 2019 The Dawn & Tint Authors
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this
//    list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its
//    contributors may be used to endorse or promote products derived from
//    this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

// Trace events are for tracking application performance and resource usage.
// Dawn uses DAWN_TRACE_EVENT* macros which map to Perfetto when enabled,
// and are no-ops otherwise.
#ifndef SRC_DAWN_PLATFORM_TRACING_TRACEEVENT_H_
#define SRC_DAWN_PLATFORM_TRACING_TRACEEVENT_H_

#if defined(DAWN_USE_PERFETTO)

#include <type_traits>

#include "perfetto/tracing/track_event.h"
#include "src/dawn/platform/tracing/trace_categories.h"

template <typename T>
perfetto::Track MakeDawnTrack(T id) {
    if constexpr (std::is_pointer_v<T>) {
        return perfetto::Track::FromPointer(id);
    } else {
        return perfetto::Track(static_cast<uint64_t>(id));
    }
}

template <typename T>
perfetto::Flow MakeDawnFlow(T id) {
    if constexpr (std::is_pointer_v<T>) {
        return perfetto::Flow::FromPointer(id);
    } else {
        return perfetto::Flow::ProcessScoped(static_cast<uint64_t>(id));
    }
}

template <typename T>
perfetto::TerminatingFlow MakeDawnTerminatingFlow(T id) {
    if constexpr (std::is_pointer_v<T>) {
        return perfetto::TerminatingFlow::FromPointer(id);
    } else {
        return perfetto::TerminatingFlow::ProcessScoped(static_cast<uint64_t>(id));
    }
}

#define DAWN_UNUSED_PLATFORM(platform) [p = platform](::perfetto::EventContext) { (void)p; }

// For new string-based macros (used in cleanly merged files)
#define DAWN_TRACE_EVENT0(platform, category, name) \
    TRACE_EVENT(category, name, DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT1(platform, category, name, arg1_name, arg1_val) \
    TRACE_EVENT(category, name, arg1_name, arg1_val, DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_BEGIN0(platform, category, name) \
    TRACE_EVENT_BEGIN(category, name, DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_END0(platform, category, name) \
    TRACE_EVENT_END(category, DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_NESTABLE_ASYNC_BEGIN0(platform, category, name, id) \
    TRACE_EVENT_BEGIN(category, name, MakeDawnTrack(id), DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_NESTABLE_ASYNC_END0(platform, category, name, id) \
    TRACE_EVENT_END(category, MakeDawnTrack(id), DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_FLOW_BEGIN1(platform, category, name, id, arg1_name, arg1_val) \
    TRACE_EVENT(category, name, MakeDawnFlow(id), arg1_name, arg1_val,                  \
                DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_FLOW_END1(platform, category, name, id, arg1_name, arg1_val) \
    TRACE_EVENT(category, name, MakeDawnTerminatingFlow(id), arg1_name, arg1_val,     \
                DAWN_UNUSED_PLATFORM(platform))
#define DAWN_TRACE_EVENT_INSTANT1(platform, category, name, arg1_name, arg1_val) \
    TRACE_EVENT_INSTANT(category, name, arg1_name, arg1_val, DAWN_UNUSED_PLATFORM(platform))

#define DAWN_DYNAMIC_STRING(str) ::perfetto::DynamicString(str)

#else

#define DAWN_DYNAMIC_STRING(str) str

#define DAWN_TRACE_EVENT0(platform, category, name) ((void)platform, (void)category, (void)name)
#define DAWN_TRACE_EVENT1(platform, category, name, arg1_name, arg1_val) \
    ((void)platform, (void)category, (void)name, (void)arg1_name, (void)arg1_val)
#define DAWN_TRACE_EVENT_BEGIN0(platform, category, name) \
    ((void)platform, (void)category, (void)name)
#define DAWN_TRACE_EVENT_END0(platform, category, name) ((void)platform, (void)category, (void)name)
#define DAWN_TRACE_EVENT_NESTABLE_ASYNC_BEGIN0(platform, category, name, id) \
    ((void)platform, (void)category, (void)name, (void)id)
#define DAWN_TRACE_EVENT_NESTABLE_ASYNC_END0(platform, category, name, id) \
    ((void)platform, (void)category, (void)name, (void)id)
#define DAWN_TRACE_EVENT_FLOW_BEGIN1(platform, category, name, id, arg1_name, arg1_val) \
    ((void)platform, (void)category, (void)name, (void)id, (void)arg1_name, (void)arg1_val)
#define DAWN_TRACE_EVENT_FLOW_END1(platform, category, name, id, arg1_name, arg1_val) \
    ((void)platform, (void)category, (void)name, (void)id, (void)arg1_name, (void)arg1_val)
#define DAWN_TRACE_EVENT_INSTANT1(platform, category, name, arg1_name, arg1_val) \
    ((void)platform, (void)category, (void)name, (void)arg1_name, (void)arg1_val)

#endif  // defined(DAWN_USE_PERFETTO)

#endif  // SRC_DAWN_PLATFORM_TRACING_TRACEEVENT_H_
