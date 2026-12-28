// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef AERO_HTTP_H
#define AERO_HTTP_H

#include <cstddef>
#include <functional>
#include <string>

namespace aero::http {

struct Request {
    std::string url;
    std::string user_agent;
    std::function<bool()> stopped;
    std::function<bool(const char* data, std::size_t size)> sink;
};

struct Response {
    int status = 0;
    std::string body;
    std::string error;
};

bool available();
Response perform(const Request& request);

}

#endif
