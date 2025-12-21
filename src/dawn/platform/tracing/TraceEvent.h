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
// Macros are provided to track:
//    Begin and end of function calls
//    Counters
//
// Events are issued against categories. Whereas LOG's
// categories are statically defined, TRACE categories are created
// implicitly with a string. For example:
//   TRACE_EVENT_INSTANT0("MY_SUBSYSTEM", "SomeImportantEvent")
//
// Events can be INSTANT, or can be pairs of BEGIN and END in the same scope:
//   TRACE_EVENT_BEGIN0("MY_SUBSYSTEM", "SomethingCostly")
//   doSomethingCostly()
//   TRACE_EVENT_END0("MY_SUBSYSTEM", "SomethingCostly")
// Note: our tools can't always determine the correct BEGIN/END pairs unless
// these are used in the same scope. Use ASYNC_BEGIN/ASYNC_END macros if you need them
// to be in separate scopes.
//
// A common use case is to trace entire function scopes. This
// issues a trace BEGIN and END automatically:
//   void doSomethingCostly() {
//     TRACE_EVENT0("MY_SUBSYSTEM", "doSomethingCostly");
//     ...
//   }
//
// Additional parameters can be associated with an event:
//   void doSomethingCostly2(int howMuch) {
//     TRACE_EVENT1("MY_SUBSYSTEM", "doSomethingCostly",
//         "howMuch", howMuch);
//     ...
//   }
//
// The trace system will automatically add to this information the
// current process id, thread id, and a timestamp in microseconds.
//
// To trace an asynchronous procedure such as an IPC send/receive, use ASYNC_BEGIN and
// ASYNC_END:
//   [single threaded sender code]
//     static int send_count = 0;
//     ++send_count;
//     TRACE_EVENT_ASYNC_BEGIN0("ipc", "message", send_count);
//     Send(new MyMessage(send_count));
//   [receive code]
//     void OnMyMessage(send_count) {
//       TRACE_EVENT_ASYNC_END0("ipc", "message", send_count);
//     }
// The third parameter is a unique ID to match ASYNC_BEGIN/ASYNC_END pairs.
// ASYNC_BEGIN and ASYNC_END can occur on any thread of any traced process. Pointers can
// be used for the ID parameter, and they will be mangled internally so that
// the same pointer on two different processes will not match. For example:
//   class MyTracedClass {
//    public:
//     MyTracedClass() {
//       TRACE_EVENT_ASYNC_BEGIN0("category", "MyTracedClass", this);
//     }
//     ~MyTracedClass() {
//       TRACE_EVENT_ASYNC_END0("category", "MyTracedClass", this);
//     }
//   }
//
// Trace event also supports counters, which is a way to track a quantity
// as it varies over time. Counters are created with the following macro:
//   TRACE_COUNTER1("MY_SUBSYSTEM", "myCounter", g_myCounterValue);
//
// Counters are process-specific. The macro itself can be issued from any
// thread, however.
//
// Sometimes, you want to track two counters at once. You can do this with two
// counter macros:
//   TRACE_COUNTER1("MY_SUBSYSTEM", "myCounter0", g_myCounterValue[0]);
//   TRACE_COUNTER1("MY_SUBSYSTEM", "myCounter1", g_myCounterValue[1]);
// Or you can do it with a combined macro:
//   TRACE_COUNTER2("MY_SUBSYSTEM", "myCounter",
//       "bytesPinned", g_myCounterValue[0],
//       "bytesAllocated", g_myCounterValue[1]);
// This indicates to the tracing UI that these counters should be displayed
// in a single graph, as a summed area chart.
//
// Since counters are in a global namespace, you may want to disembiguate with a
// unique ID, by using the TRACE_COUNTER_ID* variations.
//
// By default, trace collection is compiled in, but turned off at runtime.
// Collecting trace data is the responsibility of the embedding
// application. In Chrome's case, navigating to about:tracing will turn on
// tracing and display data collected across all active processes.
//
//
// Memory scoping note:
// Tracing copies the pointers, not the string content, of the strings passed
// in for category, name, and arg_names. Thus, the following code will
// cause problems:
//     char* str = strdup("impprtantName");
//     TRACE_EVENT_INSTANT0("SUBSYSTEM", str);  // BAD!
//     free(str);                   // Trace system now has dangling pointer
//
// To avoid this issue with the |name| and |arg_name| parameters, use the
// TRACE_EVENT_COPY_XXX overloads of the macros at additional runtime overhead.
// Notes: The category must always be in a long-lived char* (i.e. static const).
//        The |arg_values|, when used, are always deep copied with the _COPY
//        macros.
//
// When are string argument values copied:
// const char* arg_values are only referenced by default:
//     TRACE_EVENT1("category", "name",
//                  "arg1", "literal string is only referenced");
// Use TRACE_STR_COPY to force copying of a const char*:
//     TRACE_EVENT1("category", "name",
//                  "arg1", TRACE_STR_COPY("string will be copied"));
// std::string arg_values are always copied:
//     TRACE_EVENT1("category", "name",
//                  "arg1", std::string("string will be copied"));
//
//
// Thread Safety:
// A thread safe singleton and mutex are used for thread safety. Category
// enabled flags are used to limit the performance impact when the system
// is not enabled.
//
// TRACE_EVENT macros first cache a pointer to a category. The categories are
// statically allocated and safe at all times, even after exit. Fetching a
// category is protected by the TraceLog::lock_. Multiple threads initializing
// the static variable is safe, as they will be serialized by the lock and
// multiple calls will return the same pointer to the category.
//
// Then the category_enabled flag is checked. This is a unsigned char, and
// not intended to be multithread safe. It optimizes access to addTraceEvent
// which is threadsafe internally via TraceLog::lock_. The enabled flag may
// cause some threads to incorrectly call or skip calling addTraceEvent near
// the time of the system being enabled or disabled. This is acceptable as
// we tolerate some data loss while the system is being enabled/disabled and
// because addTraceEvent is threadsafe internally and checks the enabled state
// again under lock.
//
// Without the use of these static category pointers and enabled flags all
// trace points would carry a significant performance cost of aquiring a lock
// and resolving the category.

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
