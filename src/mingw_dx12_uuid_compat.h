#pragma once

#if defined(__cplusplus) && defined(_WIN32) && !defined(_MSC_VER)

#include <directx/d3d12.h>
#include <dxguids/dxguids.h>

__CRT_UUID_DECL(ID3D12Device12, 0x5af5c532, 0x4c91, 0x4cd0, 0xb5, 0x41, 0x15, 0xa4, 0x05, 0x39, 0x5f, 0xc5)

#ifndef CROSS_PLATFORM_UUIDOF
namespace aero_uuid_compat {
constexpr unsigned char nyb(char c) {
    return (c >= '0' && c <= '9') ? (c - '0')
         : (c >= 'a' && c <= 'f') ? (c - 'a' + 10)
         : (c >= 'A' && c <= 'F') ? (c - 'A' + 10)
         :  0xFF;
}
constexpr unsigned char byte_at(const char* s) { return (unsigned char)(nyb(s[0]) << 4 | nyb(s[1])); }
constexpr unsigned short short_at(const char* s, unsigned shift) { return (unsigned short)(byte_at(s) << shift); }
constexpr unsigned long word_at(const char* s, unsigned shift) { return (unsigned long)byte_at(s) << shift; }
}
#define CROSS_PLATFORM_UUIDOF(iface, spec)                                                    \
    struct iface;                                                                             \
    __CRT_UUID_DECL(iface,                                                                    \
        aero_uuid_compat::word_at(spec, 24) | aero_uuid_compat::word_at(spec + 2, 16) |     \
            aero_uuid_compat::word_at(spec + 4, 8) | aero_uuid_compat::word_at(spec + 6, 0),\
        aero_uuid_compat::short_at(spec + 9, 8) | aero_uuid_compat::short_at(spec + 11, 0), \
        aero_uuid_compat::short_at(spec + 14, 8) | aero_uuid_compat::short_at(spec + 16, 0),\
        aero_uuid_compat::byte_at(spec + 19), aero_uuid_compat::byte_at(spec + 21),         \
        aero_uuid_compat::byte_at(spec + 24), aero_uuid_compat::byte_at(spec + 26),         \
        aero_uuid_compat::byte_at(spec + 28), aero_uuid_compat::byte_at(spec + 30),         \
        aero_uuid_compat::byte_at(spec + 32), aero_uuid_compat::byte_at(spec + 34))
#endif

#endif
