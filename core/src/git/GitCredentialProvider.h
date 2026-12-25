#pragma once

#include <optional>
#include <string>

typedef struct git_credential git_credential;

namespace holder::git {

// Pluggable strategy for producing libgit2 credentials during a git network
// operation (probe/push/pull). GitRepo defaults to an
// SshAgentAndFileCredentialProvider (see SshAgentAndFileCredentialProvider.h),
// matching desktop's existing ssh-agent/~/.ssh behavior exactly. Platforms
// without a filesystem-based SSH identity (e.g. Android) can instead install
// a provider backed by a platform keystore -- see
// EcdsaDerSigningCredentialProvider.h for the concrete signing-callback case.
class GitCredentialProvider {
 public:
  virtual ~GitCredentialProvider() = default; // LCOV_EXCL_LINE

  // Called before each remote operation so retrying providers start with their
  // preferred credential again. Stateless providers need no setup.
  virtual void begin_operation() {}

  // Where to connect instead of [url], for a service the person is signed in to that takes their
  // sign-in there. When it refuses them, GitRepo starts again with [url] itself. The remote's
  // saved address stays as it is.
  virtual std::optional<std::string> signed_in_url(const std::string& /*url*/) {
    return std::nullopt;
  }

  // Mirrors libgit2's git_credential_acquire_cb contract, minus the payload
  // parameter (each provider instance is its own payload). Returns true and
  // sets *out if a credential was produced for this request; returns false
  // (leaving *out untouched) to fall through to GIT_PASSTHROUGH, e.g. because
  // allowed_types doesn't include a type this provider handles.
  virtual bool acquire(
      git_credential** out,
      const char* url,
      const char* username_from_url,
      unsigned int allowed_types
  ) = 0;
};

} // namespace holder::git
