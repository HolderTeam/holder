#pragma once

#include <curl/curl.h>

#include <cstdlib>

namespace holder::platform {

// curl's library doesn't read SSL_CERT_FILE, unlike OpenSSL and Git.
inline void use_certificate_file(CURL* request) {
  if (const char* file = std::getenv("SSL_CERT_FILE"); file && *file)
    curl_easy_setopt(request, CURLOPT_CAINFO, file);
}

} // namespace holder::platform
