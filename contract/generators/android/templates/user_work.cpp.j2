// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
#include "holder/holder_api.h"
#include <jni.h>

#include <cstdlib>
#include <cstring>
#include <new>

namespace {
struct HostContext {
  JavaVM* vm;
  jobject work;
  jmethodID waiting;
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

int waiting(void* user_data, int* out_value, char** out_error) {
  auto* ctx = static_cast<HostContext*>(user_data);
  AttachedEnv attached(ctx->vm);
  JNIEnv* env = attached.get();
  if (!env) return callback_error(nullptr, out_error, "could not attach JNI thread");
  const jboolean value = env->CallBooleanMethod(ctx->work, ctx->waiting);
  if (env->ExceptionCheck()) return callback_error(env, out_error, "host waiting failed");
  *out_value = value == JNI_TRUE ? 1 : 0;
  return 0;
}

void destroy(void* user_data) {
  auto* ctx = static_cast<HostContext*>(user_data);
  AttachedEnv attached(ctx->vm);
  if (JNIEnv* env = attached.get()) env->DeleteGlobalRef(ctx->work);
  delete ctx;
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_UserWorkHosts_registerUserWork(JNIEnv* env, jclass, jobject work) {
  if (!work) { env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), "work is required"); return; }
  auto* ctx = new (std::nothrow) HostContext{};
  if (!ctx) { env->ThrowNew(env->FindClass("java/lang/OutOfMemoryError"), "host context allocation failed"); return; }
  env->GetJavaVM(&ctx->vm);
  ctx->work = env->NewGlobalRef(work);
  jclass clazz = env->GetObjectClass(work);
  if (clazz) {
    ctx->waiting = env->GetMethodID(clazz, "waiting", "()Z");
    env->DeleteLocalRef(clazz);
  }
  if (env->ExceptionCheck() || !ctx->work || !ctx->waiting) {
    env->ExceptionClear();
    if (ctx->work) env->DeleteGlobalRef(ctx->work);
    delete ctx;
    env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), "invalid user work");
    return;
  }
  const holder_user_work_callbacks callbacks{waiting};
  holder_error* error = nullptr;
  // Core owns ctx from this call onward, including when registration fails.
  const int status = holder_register_user_work(&callbacks, ctx, destroy, &error);
  if (status != HOLDER_OK) {
    const char* message = error ? holder_error_message(error) : "user work registration failed";
    env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), message);
  }
  if (error) holder_error_destroy(error);
}
