#pragma once

#include <boost/asio/ssl/context.hpp>

namespace holder::platform {

// Trusts the certificate authorities this device does, for connections made with [context].
// The caller still asks for the certificate and host name to be checked.
void trust_system_certificates(boost::asio::ssl::context& context);

#if defined(_WIN32)
// OpenSSL's certificate check, after adding the chain Windows trusts for it, if there is one.
// For tests: trust_system_certificates sets this up.
int verify_with_windows(X509_STORE_CTX* check, void* = nullptr);
#endif

} // namespace holder::platform
