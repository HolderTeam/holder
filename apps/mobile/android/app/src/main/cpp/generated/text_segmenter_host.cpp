// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
// Calls a Kotlin TextSegmenter for core, building its Segmentation in the arena core passes.
#include "holder/holder_api.h"
#include <jni.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

namespace {
struct HostContext {
  JavaVM* vm = nullptr;
  jobject segmenter = nullptr;
  jmethodID segment = nullptr;
  jmethodID segmenter_name = nullptr;
  jmethodID tokens = nullptr;
  jmethodID sentences = nullptr;
  jmethodID size = nullptr;
  jmethodID get = nullptr;
  jmethodID start = nullptr;
  jmethodID end = nullptr;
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

// NewStringUTF expects modified UTF-8; core passes ordinary UTF-8.
jstring java_string(JNIEnv* env, const char* utf8) {
  std::u16string out;
  const auto* p = reinterpret_cast<const unsigned char*>(utf8);
  while (*p) {
    uint32_t cp = *p++;
    if (cp >= 0xf0) { cp = (cp & 7) << 18; cp |= (*p++ & 63) << 12; cp |= (*p++ & 63) << 6; cp |= *p++ & 63; }
    else if (cp >= 0xe0) { cp = (cp & 15) << 12; cp |= (*p++ & 63) << 6; cp |= *p++ & 63; }
    else if (cp >= 0xc0) { cp = (cp & 31) << 6; cp |= *p++ & 63; }
    if (cp <= 0xffff) out.push_back(static_cast<char16_t>(cp));
    else { cp -= 0x10000; out.push_back(static_cast<char16_t>(0xd800 + (cp >> 10))); out.push_back(static_cast<char16_t>(0xdc00 + (cp & 1023))); }
  }
  return env->NewString(reinterpret_cast<const jchar*>(out.data()), static_cast<jsize>(out.size()));
}

// A Kotlin string as ordinary UTF-8 in the arena; NULL when it cannot be read.
const char* arena_text(JNIEnv* env, holder_arena* arena, jstring input) {
  const jchar* chars = env->GetStringChars(input, nullptr);
  if (!chars) return nullptr;
  const jsize count = env->GetStringLength(input);
  std::string out;
  bool valid = true;
  for (jsize i = 0; i < count && valid; ++i) {
    uint32_t cp = chars[i];
    if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < count && chars[i + 1] >= 0xdc00 && chars[i + 1] <= 0xdfff) {
      cp = 0x10000 + ((cp - 0xd800) << 10) + (chars[++i] - 0xdc00);
    } else if ((cp >= 0xd800 && cp <= 0xdfff) || cp == 0) {
      valid = false;
      break;
    }
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) { out.push_back(static_cast<char>(0xc0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 63))); }
    else if (cp < 0x10000) { out.push_back(static_cast<char>(0xe0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63))); out.push_back(static_cast<char>(0x80 | (cp & 63))); }
    else { out.push_back(static_cast<char>(0xf0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 63))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63))); out.push_back(static_cast<char>(0x80 | (cp & 63))); }
  }
  env->ReleaseStringChars(input, chars);
  if (!valid) return nullptr;
  auto* copy = static_cast<char*>(holder_arena_alloc(arena, out.size() + 1));
  if (copy) std::memcpy(copy, out.c_str(), out.size() + 1);
  return copy;
}

// A Kotlin List<Span> as spans in the arena; false on failure.
bool arena_spans(JNIEnv* env, const HostContext* ctx, holder_arena* arena, jobject list, holder_span_list& out) {
  if (!list) return false;
  const jint count = env->CallIntMethod(list, ctx->size);
  if (env->ExceptionCheck() || count < 0) return false;
  auto* items = static_cast<holder_span*>(holder_arena_alloc(arena, sizeof(holder_span) * static_cast<size_t>(count)));
  if (!items) return false;
  for (jint i = 0; i < count; ++i) {
    jobject span = env->CallObjectMethod(list, ctx->get, i);
    if (env->ExceptionCheck() || !span) return false;
    items[i].start = env->CallIntMethod(span, ctx->start);
    items[i].end = env->CallIntMethod(span, ctx->end);
    env->DeleteLocalRef(span);
    if (env->ExceptionCheck()) return false;
  }
  out.items = items;
  out.count = static_cast<size_t>(count);
  return true;
}

int segment(void* user_data, const char* text, const char* language, struct holder_arena* arena,
            struct holder_segmentation* out, char** out_error) {
  auto* ctx = static_cast<HostContext*>(user_data);
  AttachedEnv attached(ctx->vm);
  JNIEnv* env = attached.get();
  if (!env) return callback_error(nullptr, out_error, "could not attach JNI thread");
  if (env->PushLocalFrame(16) != JNI_OK) return callback_error(env, out_error, "could not reserve JNI references");
  jstring j_text = java_string(env, text);
  jstring j_language = language ? java_string(env, language) : nullptr;
  if (!j_text || (language && !j_language) || env->ExceptionCheck()) {
    env->PopLocalFrame(nullptr);
    return callback_error(env, out_error, "could not pass the text to the host");
  }
  jobject result = env->CallObjectMethod(ctx->segmenter, ctx->segment, j_text, j_language);
  if (env->ExceptionCheck() || !result) {
    env->PopLocalFrame(nullptr);
    return callback_error(env, out_error, "host segment failed");
  }
  auto name = static_cast<jstring>(env->CallObjectMethod(result, ctx->segmenter_name));
  out->segmenter = name && !env->ExceptionCheck() ? arena_text(env, arena, name) : nullptr;
  const bool read = out->segmenter &&
                    arena_spans(env, ctx, arena, env->CallObjectMethod(result, ctx->tokens), out->tokens) &&
                    arena_spans(env, ctx, arena, env->CallObjectMethod(result, ctx->sentences), out->sentences);
  env->PopLocalFrame(nullptr);
  return read ? 0 : callback_error(env, out_error, "could not read the host's segmentation");
}

void destroy(void* user_data) {
  auto* ctx = static_cast<HostContext*>(user_data);
  AttachedEnv attached(ctx->vm);
  if (JNIEnv* env = attached.get()) env->DeleteGlobalRef(ctx->segmenter);
  delete ctx;
}

jmethodID method(JNIEnv* env, const char* type, const char* name, const char* signature) {
  jclass found = env->FindClass(type);
  if (!found) return nullptr;
  jmethodID id = env->GetMethodID(found, name, signature);
  env->DeleteLocalRef(found);
  return id;
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_TextHosts_registerTextSegmenter(JNIEnv* env, jclass, jobject segmenter) {
  if (!segmenter) { env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), "segmenter is required"); return; }
  auto* ctx = new (std::nothrow) HostContext{};
  if (!ctx) { env->ThrowNew(env->FindClass("java/lang/OutOfMemoryError"), "host context allocation failed"); return; }
  env->GetJavaVM(&ctx->vm);
  ctx->segmenter = env->NewGlobalRef(segmenter);
  ctx->segment = method(env, "team/holder/android/contract/TextSegmenter", "segment",
                        "(Ljava/lang/String;Ljava/lang/String;)Lteam/holder/android/contract/Segmentation;");
  ctx->segmenter_name = method(env, "team/holder/android/contract/Segmentation", "getSegmenter", "()Ljava/lang/String;");
  ctx->tokens = method(env, "team/holder/android/contract/Segmentation", "getTokens", "()Ljava/util/List;");
  ctx->sentences = method(env, "team/holder/android/contract/Segmentation", "getSentences", "()Ljava/util/List;");
  ctx->size = method(env, "java/util/List", "size", "()I");
  ctx->get = method(env, "java/util/List", "get", "(I)Ljava/lang/Object;");
  ctx->start = method(env, "team/holder/android/contract/Span", "getStart", "()I");
  ctx->end = method(env, "team/holder/android/contract/Span", "getEnd", "()I");
  if (env->ExceptionCheck() || !ctx->segmenter || !ctx->segment || !ctx->segmenter_name || !ctx->tokens ||
      !ctx->sentences || !ctx->size || !ctx->get || !ctx->start || !ctx->end) {
    env->ExceptionClear();
    if (ctx->segmenter) env->DeleteGlobalRef(ctx->segmenter);
    delete ctx;
    env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), "invalid text segmenter");
    return;
  }
  const holder_text_segmenter_callbacks callbacks{segment};
  holder_error* error = nullptr;
  // Core owns ctx from this call onward, including when registration fails.
  const int status = holder_register_text_segmenter(&callbacks, ctx, destroy, &error);
  if (status != HOLDER_OK) {
    const char* message = error ? holder_error_message(error) : "host registration failed";
    env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), message);
  }
  if (error) holder_error_destroy(error);
}
