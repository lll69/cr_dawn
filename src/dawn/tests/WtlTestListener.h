// Copyright 2026 The Dawn & Tint Authors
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

// WtlTestListener.h
//
// Header-only helper that adds a WTT (Windows Test Technology) ".wtl" output format to
// GoogleTest-based Dawn test binaries, in addition to the built-in "xml" and
// "json" formats.
//
// Usage (from a test main, before testing::InitGoogleTest):
//
//   std::string wtlPath = dawn::wtl::ExtractWtlOutputPath(&argc, argv);
//   testing::InitGoogleTest(&argc, argv);
//   dawn::wtl::MaybeRegisterWtlListener(wtlPath);
//   return RUN_ALL_TESTS();
//
// Enable at run time with:
//
//   dawn_end2end_tests --gtest_output=wtl:dawn_test_output.wtl
//
// ExtractWtlOutputPath() removes the "--gtest_output=wtl:<path>" argument from
// argv so that GoogleTest does not see an unrecognized output format (which would
// otherwise emit a warning and fall back to writing an XML file).

#ifndef SRC_DAWN_TESTS_WTLTESTLISTENER_H_
#define SRC_DAWN_TESTS_WTLTESTLISTENER_H_

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

#include "gtest/gtest.h"

namespace dawn::wtl {

namespace detail {

inline std::string XmlEscape(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (unsigned char c : in) {
        switch (c) {
            case '&':
                out += "&amp;";
                break;
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '"':
                out += "&quot;";
                break;
            case '\'':
                out += "&apos;";
                break;
            case '\t':
                out += "&#9;";
                break;
            case '\n':
                out += "&#10;";
                break;
            case '\r':
                out += "&#13;";
                break;
            default:
                out += c < 0x20 ? ' ' : static_cast<char>(c);
                break;
        }
    }
    return out;
}

inline std::string WttTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &time);
#else
    localtime_r(&time, &tm_buf);
#endif
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    std::ostringstream timestamp;
    timestamp << tm_buf.tm_year + 1900 << ':' << tm_buf.tm_mon + 1 << ':' << tm_buf.tm_mday << ' '
              << tm_buf.tm_hour << ':' << tm_buf.tm_min << ':' << tm_buf.tm_sec << ':'
              << milliseconds.count();
    return timestamp.str();
}

inline std::string MachineName() {
    if (const char* name = std::getenv("COMPUTERNAME")) {
        return name;
    }
    if (const char* name = std::getenv("HOSTNAME")) {
        return name;
    }
    return "localhost";
}

inline int ProcessId() {
#if defined(_WIN32)
    return _getpid();
#else
    return static_cast<int>(getpid());
#endif
}

inline std::string TruncateUtf8(std::string_view input, size_t maxBytes) {
    if (input.size() <= maxBytes) {
        return std::string(input);
    }
    size_t size = maxBytes;
    while (size > 0 && (static_cast<unsigned char>(input[size]) & 0xC0) == 0x80) {
        --size;
    }
    return std::string(input.substr(0, size));
}

inline std::u16string Utf8ToUtf16(std::string_view input) {
    std::u16string output;
    output.reserve(input.size());
    size_t index = 0;
    while (index < input.size()) {
        const uint8_t first = static_cast<uint8_t>(input[index]);
        uint32_t codePoint = 0;
        uint32_t minimum = 0;
        size_t length = 0;
        if (first < 0x80) {
            codePoint = first;
            length = 1;
        } else if ((first & 0xE0) == 0xC0) {
            codePoint = first & 0x1F;
            minimum = 0x80;
            length = 2;
        } else if ((first & 0xF0) == 0xE0) {
            codePoint = first & 0x0F;
            minimum = 0x800;
            length = 3;
        } else if ((first & 0xF8) == 0xF0) {
            codePoint = first & 0x07;
            minimum = 0x10000;
            length = 4;
        }

        bool valid = length != 0 && index + length <= input.size();
        for (size_t offset = 1; valid && offset < length; ++offset) {
            const uint8_t continuation = static_cast<uint8_t>(input[index + offset]);
            valid = (continuation & 0xC0) == 0x80;
            if (valid) {
                codePoint = (codePoint << 6) | (continuation & 0x3F);
            }
        }
        valid = valid && codePoint >= minimum && codePoint <= 0x10FFFF &&
                !(codePoint >= 0xD800 && codePoint <= 0xDFFF);
        if (!valid) {
            codePoint = 0xFFFD;
            length = 1;
        }
        index += length;

        if (codePoint <= 0xFFFF) {
            output.push_back(static_cast<char16_t>(codePoint));
        } else {
            codePoint -= 0x10000;
            output.push_back(static_cast<char16_t>(0xD800 + (codePoint >> 10)));
            output.push_back(static_cast<char16_t>(0xDC00 + (codePoint & 0x3FF)));
        }
    }
    return output;
}

inline bool WriteUtf16File(const std::string& path, std::string_view contents) {
    std::ofstream out(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    constexpr char kBom[] = {static_cast<char>(0xFF), static_cast<char>(0xFE)};
    out.write(kBom, sizeof(kBom));
    for (char16_t codeUnit : Utf8ToUtf16(contents)) {
        const char bytes[] = {static_cast<char>(codeUnit & 0xFF),
                              static_cast<char>((codeUnit >> 8) & 0xFF)};
        out.write(bytes, sizeof(bytes));
    }
    return out.good();
}

}  // namespace detail

// GoogleTest listener that writes a UTF-16 WTT Logger log at the end of the run.
class WtlTestListener : public testing::EmptyTestEventListener {
  public:
    explicit WtlTestListener(std::string path) : mPath(std::move(path)) {}

    void OnTestProgramEnd(const testing::UnitTest& unit_test) override {
        std::ostringstream out;
        out << "<?xml version=\"1.0\" encoding=\"utf-16\"?>\n";
        out << "<WTT-Logger>\n";
        out << "  <RTI ID=\"1\" Machine=\"" << detail::XmlEscape(detail::MachineName())
            << "\" ProcessName=\"dawn_end2end_tests\" ProcessID=\"" << detail::ProcessId()
            << "\" BaseTime=\"" << detail::WttTimestamp() << "\" Frequency=\"1\" />\n";
        out << "  <CTX ID=\"1\" Current=\"WTTLOG\" Parent=\"ROOT\" />\n";

        int passed = 0;
        int failed = 0;
        int blocked = 0;
        int skipped = 0;
        for (int s = 0; s < unit_test.total_test_suite_count(); ++s) {
            const testing::TestSuite* suite = unit_test.GetTestSuite(s);
            if (suite == nullptr) {
                continue;
            }
            for (int i = 0; i < suite->total_test_count(); ++i) {
                const testing::TestInfo* info = suite->GetTestInfo(i);
                if (info == nullptr || !info->should_run()) {
                    continue;
                }
                const testing::TestResult* result = info->result();
                if (result != nullptr && result->Skipped()) {
                    ++skipped;
                    continue;
                }
                const char* wttResult = "Blocked";
                if (result != nullptr && result->Failed()) {
                    ++failed;
                    wttResult = "Fail";
                } else if (result != nullptr && result->Passed()) {
                    ++passed;
                    wttResult = "Pass";
                } else {
                    ++blocked;
                }
                WriteTest(out, suite->name(), info, wttResult);
            }
        }

        out << "  <PFRollup Total=\"" << passed + failed + blocked + skipped << "\""
            << " Passed=\"" << passed << "\""
            << " Failed=\"" << failed << "\""
            << " Blocked=\"" << blocked << "\""
            << " Warned=\"0\""
            << " Skipped=\"" << skipped << "\" />\n";
        out << "</WTT-Logger>\n";

        if (!detail::WriteUtf16File(mPath, out.str())) {
            std::fprintf(stderr, "[wtl] Failed to write WTL log file: %s\n", mPath.c_str());
        }
    }

  private:
    static void WriteTest(std::ostringstream& out,
                          const std::string& suiteName,
                          const testing::TestInfo* info,
                          const char* wttResult) {
        const std::string fullName = suiteName + "." + info->name();
        const testing::TestResult* result = info->result();
        out << "  <StartTest Title=\"" << detail::XmlEscape(fullName) << "\" TUID=\"\">\n";
        out << "  </StartTest>\n";

        std::ostringstream error;
        if (result != nullptr) {
            for (int p = 0; p < result->total_part_count(); ++p) {
                const testing::TestPartResult& part = result->GetTestPartResult(p);
                if (part.passed()) {
                    continue;
                }
                if (error.tellp() > 0) {
                    error << '\n';
                }
                if (part.file_name() != nullptr) {
                    error << part.file_name() << ':' << part.line_number() << '\n';
                }
                error << part.message();
            }
        }
        const std::string errorText = detail::TruncateUtf8(error.str(), 4096);
        if (!errorText.empty()) {
            out << "  <Err UserText=\"" << detail::XmlEscape(errorText) << "\">\n";
            out << "  </Err>\n";
        }

        out << "  <EndTest Title=\"" << detail::XmlEscape(fullName) << "\" TUID=\"\" Result=\""
            << wttResult << "\" Repro=\"\">\n";
        out << "  </EndTest>\n";
    }

    std::string mPath;
};

// Scans argv for "--gtest_output=wtl[:<path>]", captures the path (defaulting to
// "test_detail.wtl"), removes the argument from argv, and returns the path.
// Returns an empty string when no such argument is present.
inline std::string ExtractWtlOutputPath(int* argc, char** argv) {
    constexpr std::string_view kPrefix = "--gtest_output=wtl";
    std::string path;
    int writeIdx = 1;
// argv is a raw pointer array; the indexing below is intentionally bounded by
// *argc. Opt out of -Wunsafe-buffer-usage for this small, checked region.
#if defined(__clang__)
#pragma clang unsafe_buffer_usage begin
#endif
    for (int i = 1; i < *argc; ++i) {
        const std::string_view arg(argv[i]);
        const bool isWtlOutput = arg.substr(0, kPrefix.size()) == kPrefix &&
                                 (arg.size() == kPrefix.size() || arg[kPrefix.size()] == ':');
        if (isWtlOutput) {
            if (arg.size() > kPrefix.size() + 1 && arg[kPrefix.size()] == ':') {
                path = std::string(arg.substr(kPrefix.size() + 1));
            } else {
                path = "test_detail.wtl";
            }
            // Skip (remove) this argument from argv.
            continue;
        }
        argv[writeIdx++] = argv[i];
    }
    for (int i = writeIdx; i < *argc; ++i) {
        argv[i] = nullptr;
    }
#if defined(__clang__)
#pragma clang unsafe_buffer_usage end
#endif
    *argc = writeIdx;
    return path;
}

// Registers the WTL listener when path is non-empty. Call after
// testing::InitGoogleTest so the listener list is initialized.
inline void MaybeRegisterWtlListener(const std::string& path) {
    if (path.empty()) {
        return;
    }
    testing::UnitTest::GetInstance()->listeners().Append(new WtlTestListener(path));
}

}  // namespace dawn::wtl

#endif  // SRC_DAWN_TESTS_WTLTESTLISTENER_H_
