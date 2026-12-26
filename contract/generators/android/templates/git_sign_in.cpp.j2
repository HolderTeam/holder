// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
#include "holder/holder_api.h"
#include <jni.h>

#include <cstdlib>
#include <cstring>
#include <new>

namespace {
struct HostContext {
  JavaVM* vm;
  jobject sign_in;
  jmethodID access_token;
  jmethodID account;
};

class AttachedEnv {
 public:
  explicit AttachedEnv(JavaVM* vm) : vm_(vm) {
    const jint result = vm->GetEnv(reinterpret_cast<void**>(&env_), JNI_VERSION_1_6);
    if (result == JNI_EDETACHED) {
      if (vm->AttachCurrentThread(&env_, nullptr) == JNI_OK) attached_ = true;
      else env_ = nullptr;
    } else if (result != JNI_OK) env_ = nullptr;
  }
  ~AttachedEnv() { if (attached_) vm_->DetachCurrentThread(); }
  JNIEnv* get() const { return env_; }
 private:
  JavaVM* vm_;
  JNIEnv* env_ = nullptr;
  bool attached_ = false;
};

int callback_error(JNIEnv* env, char** out_error, const char* message) {
  if (env && env->ExceptionCheck()) env->ExceptionClear();
  if (out_error) {
    const size_t length = std::strlen(message) + 1;
    *out_error = static_cast<char*>(std::malloc(length));
    if (*out_error) std::memcpy(*out_error, message, length);
  }
  return 1;
}

// A string the host may leave out: null stays null.
int optional_string(void* user_data, jmethodID method, const char* failure, char** out_value, char** out_error) {
  auto* ctx = static_cast<HostContext*>(user_data);
  *out_value = nullptr;
  AttachedEnv attached(ctx->vm);
  JNIEnv* env = attached.get();
  if (!env) return callback_error(nullptr, out_error, "could not attach JNI thread");
  auto value = static_cast<jstring>(env->CallObjectMethod(ctx->sign_in, method));
  if (env->ExceptionCheck()) return callback_error(env, out_error, failure);
  if (!value) return 0;
  const char* chars = env->GetStringUTFChars(value, nullptr);
  if (chars) {
    const size_t length = std::strlen(chars) + 1;
    *out_value = static_cast<char*>(std::malloc(length));
    if (*out_value) std::memcpy(*out_value, chars, length);
    env->ReleaseStringUTFChars(value, chars);
  }
  env->DeleteLocalRef(value);
  return *out_value ? 0 : callback_error(env, out_error, failure);
}

int access_token(void* user_data, char** out_value, char** out_error) {
  return optional_string(user_data, static_cast<HostContext*>(user_data)->access_token,
                         "host access_token failed", out_value, out_error);
}

int account(void* user_data, char** out_value, char** out_error) {
  return optional_string(user_data, static_cast<HostContext*>(user_data)->account,
                         "host account failed", out_value, out_error);
}

void destroy(void* user_data) {
  auto* ctx = static_cast<HostContext*>(user_data);
  AttachedEnv attached(ctx->vm);
  if (JNIEnv* env = attached.get()) env->DeleteGlobalRef(ctx->sign_in);
  delete ctx;
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_GitSignInHosts_registerGitSignIn(JNIEnv* env, jclass, jobject sign_in) {
  if (!sign_in) { env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), "sign-in is required"); return; }
  auto* ctx = new (std::nothrow) HostContext{};
  if (!ctx) { env->ThrowNew(env->FindClass("java/lang/OutOfMemoryError"), "host context allocation failed"); return; }
  env->GetJavaVM(&ctx->vm);
  ctx->sign_in = env->NewGlobalRef(sign_in);
  jclass clazz = env->GetObjectClass(sign_in);
  if (clazz) {
    ctx->access_token = env->GetMethodID(clazz, "accessToken", "()Ljava/lang/String;");
    if (!env->ExceptionCheck()) ctx->account = env->GetMethodID(clazz, "account", "()Ljava/lang/String;");
    env->DeleteLocalRef(clazz);
  }
  if (env->ExceptionCheck() || !ctx->sign_in || !ctx->access_token || !ctx->account) {
    env->ExceptionClear();
    if (ctx->sign_in) env->DeleteGlobalRef(ctx->sign_in);
    delete ctx;
    env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), "invalid sign-in");
    return;
  }
  const holder_git_sign_in_callbacks callbacks{access_token, account};
  holder_error* error = nullptr;
  // Core owns ctx from this call onward, including when registration fails.
  const int status = holder_register_git_sign_in(&callbacks, ctx, destroy, &error);
  if (status != HOLDER_OK) {
    const char* message = error ? holder_error_message(error) : "sign-in registration failed";
    env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), message);
  }
  if (error) holder_error_destroy(error);
}
