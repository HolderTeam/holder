#pragma once

#include "platform/CertificateFile.h"

#include <curl/curl.h>

namespace holder::platform {

// curl's library doesn't read SSL_CERT_FILE. It gets only a file Holder found, not one the person
// set: curl would trust that and nothing else, so downloads that worked would stop. Returns whether
// it got one.
inline bool use_certificate_file(CURL* request) {
  const auto& file = found_certificate_file();
  return !file.empty() &&
         curl_easy_setopt(request, CURLOPT_CAINFO, file.string().c_str()) == CURLE_OK;
}

} // namespace holder::platform
