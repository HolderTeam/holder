// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
#include "holder/holder_api.h"
#include <jni.h>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// The generated Kotlin client (team.holder.android.contract) over core's C API: each
// operation converts its Kotlin arguments to the C API's, calls it, and converts its result
// back, or throws the Kotlin exception for the C error code.

namespace {

struct Arena {
  holder_arena* value = holder_arena_new();
  ~Arena() { holder_arena_free(value); }
};

// What a call's C arguments point into, kept until the call returns.
class Keep {
 public:
  const char* text(std::string value) {
    texts_.push_back(std::move(value));
    return texts_.back().c_str();
  }
  template <class T> T* make(std::size_t count = 1) {
    std::shared_ptr<T[]> block(new T[count]());
    T* data = block.get();
    blocks_.push_back(std::move(block));
    return data;
  }

 private:
  std::deque<std::string> texts_;
  std::vector<std::shared_ptr<void>> blocks_;
};

// Local references made while building one object, deleted when it is built.
class Locals {
 public:
  explicit Locals(JNIEnv* env) : env_(env) {}
  ~Locals() {
    for (jobject ref : refs_)
      if (ref) env_->DeleteLocalRef(ref);
  }
  jobject add(jobject ref) {
    refs_.push_back(ref);
    return ref;
  }

 private:
  JNIEnv* env_;
  std::vector<jobject> refs_;
};

jclass global_class(JNIEnv* env, const char* name) {
  jclass local = env->FindClass(name);
  if (!local) return nullptr;
  auto global = static_cast<jclass>(env->NewGlobalRef(local));
  env->DeleteLocalRef(local);
  return global;
}

void throw_class(JNIEnv* env, const char* name, const char* message) {
  if (env->ExceptionCheck()) return;
  jclass type = env->FindClass(name);
  if (type) env->ThrowNew(type, message);
}

void fail(JNIEnv* env, const char* message) {
  throw_class(env, "team/holder/android/contract/InvalidArgumentException", message);
}

void throw_status(JNIEnv* env, int status, holder_error* error) {
  std::string message = error ? holder_error_message(error) : "contract operation failed";
  if (error) holder_error_destroy(error);
  const char* type = "team/holder/android/contract/UnexpectedFailureException";
  switch (status) {
  case 4000: type = "team/holder/android/contract/InvalidArgumentException"; break;
  case 4001: type = "team/holder/android/contract/RecoveryTokenInvalidException"; break;
  case 4002: type = "team/holder/android/contract/RebuildFailedException"; break;
  case 4003: type = "team/holder/android/contract/RecoveryTokenFromAnotherVersionException"; break;
  case 4030: type = "team/holder/android/contract/AccessDeniedException"; break;
  case 4040: type = "team/holder/android/contract/NotFoundException"; break;
  case 4090: type = "team/holder/android/contract/ConflictException"; break;
  case 4091: type = "team/holder/android/contract/KeyMissingException"; break;
  case 4092: type = "team/holder/android/contract/HierarchyInvalidException"; break;
  case 4093: type = "team/holder/android/contract/HistoryKeyUnavailableException"; break;
  case 4094: type = "team/holder/android/contract/RevisionAmbiguousException"; break;
  case 4095: type = "team/holder/android/contract/NotTrashedException"; break;
  case 4096: type = "team/holder/android/contract/RepositoryLockedException"; break;
  case 4130: type = "team/holder/android/contract/HistoryResponseTooLargeException"; break;
  case 4220: type = "team/holder/android/contract/InvalidMoveException"; break;
  case 5000: type = "team/holder/android/contract/UnexpectedFailureException"; break;
  case 5001: type = "team/holder/android/contract/AllocationFailureException"; break;
  case 5002: type = "team/holder/android/contract/DataCorruptedException"; break;
  case 5030: type = "team/holder/android/contract/KeyringUnavailableException"; break;
  case 5031: type = "team/holder/android/contract/HistoryUnavailableException"; break;
  default: break;
  }
  throw_class(env, type, message.c_str());
}

// NewStringUTF expects modified UTF-8; the contract uses ordinary UTF-8.
jstring string(JNIEnv* env, const char* utf8) {
  if (!utf8) return nullptr;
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

bool utf8(JNIEnv* env, jstring input, std::string& out) {
  const jchar* chars = env->GetStringChars(input, nullptr);
  if (!chars) return false;
  const jsize count = env->GetStringLength(input);
  for (jsize i = 0; i < count; ++i) {
    uint32_t cp = chars[i];
    if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < count &&
        chars[i + 1] >= 0xdc00 && chars[i + 1] <= 0xdfff) {
      cp = 0x10000 + ((cp - 0xd800) << 10) + (chars[++i] - 0xdc00);
    } else if (cp >= 0xd800 && cp <= 0xdfff) {
      env->ReleaseStringChars(input, chars);
      fail(env, "unpaired UTF-16 surrogate"); return false;
    }
    if (cp == 0) {
      env->ReleaseStringChars(input, chars);
      fail(env, "NUL is not allowed in C strings"); return false;
    }
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
      out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 63)));
    } else if (cp < 0x10000) {
      out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63)));
      out.push_back(static_cast<char>(0x80 | (cp & 63)));
    } else {
      out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 63)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63)));
      out.push_back(static_cast<char>(0x80 | (cp & 63)));
    }
  }
  env->ReleaseStringChars(input, chars);
  return true;
}

// A Kotlin string as a C string the call can use, NULL for null.
bool c_text(JNIEnv* env, jstring value, Keep& keep, const char*& out) {
  if (!value) {
    out = nullptr;
    return true;
  }
  std::string text;
  if (!utf8(env, value, text)) return false;
  out = keep.text(std::move(text));
  return true;
}

[[maybe_unused]] jobject box_int32(JNIEnv* env, int32_t value) {
  static const jclass type = global_class(env, "java/lang/Integer");
  static const jmethodID of = env->GetStaticMethodID(type, "valueOf", "(I)Ljava/lang/Integer;");
  return env->CallStaticObjectMethod(type, of, static_cast<jint>(value));
}

[[maybe_unused]] jobject box_int64(JNIEnv* env, int64_t value) {
  static const jclass type = global_class(env, "java/lang/Long");
  static const jmethodID of = env->GetStaticMethodID(type, "valueOf", "(J)Ljava/lang/Long;");
  return env->CallStaticObjectMethod(type, of, static_cast<jlong>(value));
}

[[maybe_unused]] jobject box_float64(JNIEnv* env, double value) {
  static const jclass type = global_class(env, "java/lang/Double");
  static const jmethodID of = env->GetStaticMethodID(type, "valueOf", "(D)Ljava/lang/Double;");
  return env->CallStaticObjectMethod(type, of, static_cast<jdouble>(value));
}

[[maybe_unused]] jobject box_bool(JNIEnv* env, bool value) {
  static const jclass type = global_class(env, "java/lang/Boolean");
  static const jmethodID of = env->GetStaticMethodID(type, "valueOf", "(Z)Ljava/lang/Boolean;");
  return env->CallStaticObjectMethod(type, of, static_cast<jboolean>(value ? JNI_TRUE : JNI_FALSE));
}

[[maybe_unused]] int32_t unbox_int32(JNIEnv* env, jobject value) {
  static const jclass type = global_class(env, "java/lang/Integer");
  static const jmethodID get = env->GetMethodID(type, "intValue", "()I");
  return static_cast<int32_t>(env->CallIntMethod(value, get));
}

[[maybe_unused]] int64_t unbox_int64(JNIEnv* env, jobject value) {
  static const jclass type = global_class(env, "java/lang/Long");
  static const jmethodID get = env->GetMethodID(type, "longValue", "()J");
  return static_cast<int64_t>(env->CallLongMethod(value, get));
}

[[maybe_unused]] double unbox_float64(JNIEnv* env, jobject value) {
  static const jclass type = global_class(env, "java/lang/Double");
  static const jmethodID get = env->GetMethodID(type, "doubleValue", "()D");
  return static_cast<double>(env->CallDoubleMethod(value, get));
}

[[maybe_unused]] bool unbox_bool(JNIEnv* env, jobject value) {
  static const jclass type = global_class(env, "java/lang/Boolean");
  static const jmethodID get = env->GetMethodID(type, "booleanValue", "()Z");
  return env->CallBooleanMethod(value, get) == JNI_TRUE;
}

// A Kotlin enum's position, counting from 0; C counts the same choices from 1.
[[maybe_unused]] int ordinal(JNIEnv* env, jobject value) {
  static const jclass type = global_class(env, "java/lang/Enum");
  static const jmethodID get = env->GetMethodID(type, "ordinal", "()I");
  return static_cast<int>(env->CallIntMethod(value, get));
}

jobject new_list(JNIEnv* env, std::size_t size) {
  static const jclass type = global_class(env, "java/util/ArrayList");
  static const jmethodID make = env->GetMethodID(type, "<init>", "(I)V");
  return env->NewObject(type, make, static_cast<jint>(size));
}

bool list_add(JNIEnv* env, jobject list, jobject item) {
  static const jclass type = global_class(env, "java/util/List");
  static const jmethodID add = env->GetMethodID(type, "add", "(Ljava/lang/Object;)Z");
  env->CallBooleanMethod(list, add, item);
  if (item) env->DeleteLocalRef(item);
  return !env->ExceptionCheck();
}

template <class T, class F>
jobject to_java_list(JNIEnv* env, const T* items, std::size_t count, F convert) {
  jobject list = new_list(env, count);
  if (!list) return nullptr;
  for (std::size_t i = 0; i < count; ++i) {
    jobject item = convert(items[i]);
    if (env->ExceptionCheck() || !list_add(env, list, item)) {
      env->DeleteLocalRef(list);
      return nullptr;
    }
  }
  return list;
}

template <class P, class F>
bool from_java_list(JNIEnv* env, jobject list, Keep& keep, P*& items, std::size_t& count, F convert) {
  using T = std::remove_const_t<P>;
  static const jclass type = global_class(env, "java/util/List");
  static const jmethodID size_of = env->GetMethodID(type, "size", "()I");
  static const jmethodID get = env->GetMethodID(type, "get", "(I)Ljava/lang/Object;");
  const jint size = env->CallIntMethod(list, size_of);
  if (env->ExceptionCheck()) return false;
  T* out = keep.make<T>(static_cast<std::size_t>(size));
  for (jint i = 0; i < size; ++i) {
    jobject item = env->CallObjectMethod(list, get, i);
    if (env->ExceptionCheck()) return false;
    const bool converted = item ? convert(item, out[i]) : (fail(env, "a list item must not be null"), false);
    if (item) env->DeleteLocalRef(item);
    if (!converted) return false;
  }
  items = out;
  count = static_cast<std::size_t>(size);
  return true;
}

jobject new_map(JNIEnv* env) {
  static const jclass type = global_class(env, "java/util/LinkedHashMap");
  static const jmethodID make = env->GetMethodID(type, "<init>", "()V");
  return env->NewObject(type, make);
}

bool map_put(JNIEnv* env, jobject map, jobject key, jobject value) {
  static const jclass type = global_class(env, "java/util/Map");
  static const jmethodID put = env->GetMethodID(type, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  jobject previous = env->CallObjectMethod(map, put, key, value);
  if (previous) env->DeleteLocalRef(previous);
  if (key) env->DeleteLocalRef(key);
  if (value) env->DeleteLocalRef(value);
  return !env->ExceptionCheck();
}

template <class M> jobject to_java_text_map(JNIEnv* env, const M& value) {
  jobject map = new_map(env);
  if (!map) return nullptr;
  for (std::size_t i = 0; i < value.count; ++i) {
    if (!map_put(env, map, string(env, value.items[i].key), string(env, value.items[i].values))) {
      env->DeleteLocalRef(map);
      return nullptr;
    }
  }
  return map;
}

template <class M> jobject to_java_list_map(JNIEnv* env, const M& value) {
  jobject map = new_map(env);
  if (!map) return nullptr;
  for (std::size_t i = 0; i < value.count; ++i) {
    const auto& values = value.items[i].values;
    jobject list = to_java_list(env, values.items, values.count, [&](const char* text) -> jobject { return string(env, text); });
    if (!list || !map_put(env, map, string(env, value.items[i].key), list)) {
      env->DeleteLocalRef(map);
      return nullptr;
    }
  }
  return map;
}

// Calls convert(key, value) for each entry of a Kotlin map, in its iteration order.
template <class F> bool for_each_entry(JNIEnv* env, jobject map, F convert) {
  static const jclass map_type = global_class(env, "java/util/Map");
  static const jclass set_type = global_class(env, "java/util/Set");
  static const jclass iterator_type = global_class(env, "java/util/Iterator");
  static const jclass entry_type = global_class(env, "java/util/Map$Entry");
  static const jmethodID entries = env->GetMethodID(map_type, "entrySet", "()Ljava/util/Set;");
  static const jmethodID iterator = env->GetMethodID(set_type, "iterator", "()Ljava/util/Iterator;");
  static const jmethodID has_next = env->GetMethodID(iterator_type, "hasNext", "()Z");
  static const jmethodID next = env->GetMethodID(iterator_type, "next", "()Ljava/lang/Object;");
  static const jmethodID key_of = env->GetMethodID(entry_type, "getKey", "()Ljava/lang/Object;");
  static const jmethodID value_of = env->GetMethodID(entry_type, "getValue", "()Ljava/lang/Object;");
  Locals locals(env);
  jobject set = locals.add(env->CallObjectMethod(map, entries));
  if (!set) return false;
  jobject it = locals.add(env->CallObjectMethod(set, iterator));
  if (!it) return false;
  while (env->CallBooleanMethod(it, has_next) == JNI_TRUE) {
    Locals entry_locals(env);
    jobject entry = entry_locals.add(env->CallObjectMethod(it, next));
    jobject key = entry_locals.add(env->CallObjectMethod(entry, key_of));
    jobject value = entry_locals.add(env->CallObjectMethod(entry, value_of));
    if (env->ExceptionCheck()) return false;
    if (!key || !value) { fail(env, "a map key or value must not be null"); return false; }
    if (!convert(static_cast<jstring>(key), value)) return false;
  }
  return !env->ExceptionCheck();
}

jint map_size(JNIEnv* env, jobject map) {
  static const jclass type = global_class(env, "java/util/Map");
  static const jmethodID size = env->GetMethodID(type, "size", "()I");
  return env->CallIntMethod(map, size);
}

template <class M> bool from_java_text_map(JNIEnv* env, jobject map, Keep& keep, M& out) {
  using Entry = std::remove_cv_t<std::remove_pointer_t<decltype(out.items)>>;
  const jint size = map_size(env, map);
  if (env->ExceptionCheck()) return false;
  Entry* entries = keep.make<Entry>(static_cast<std::size_t>(size));
  std::size_t i = 0;
  if (!for_each_entry(env, map, [&](jstring key, jobject value) {
        if (i >= static_cast<std::size_t>(size)) return false;
        Entry& entry = entries[i++];
        return c_text(env, key, keep, entry.key) && c_text(env, static_cast<jstring>(value), keep, entry.values);
      }))
    return false;
  out.items = entries;
  out.count = i;
  return true;
}

template <class M> bool from_java_list_map(JNIEnv* env, jobject map, Keep& keep, M& out) {
  using Entry = std::remove_cv_t<std::remove_pointer_t<decltype(out.items)>>;
  const jint size = map_size(env, map);
  if (env->ExceptionCheck()) return false;
  Entry* entries = keep.make<Entry>(static_cast<std::size_t>(size));
  std::size_t i = 0;
  if (!for_each_entry(env, map, [&](jstring key, jobject value) {
        if (i >= static_cast<std::size_t>(size)) return false;
        Entry& entry = entries[i++];
        return c_text(env, key, keep, entry.key) &&
               from_java_list(env, value, keep, entry.values.items, entry.values.count,
                              [&](jobject text, const char*& element) { return c_text(env, static_cast<jstring>(text), keep, element); });
      }))
    return false;
  out.items = entries;
  out.count = i;
  return true;
}

bool from_java_change(JNIEnv* env, jobject change, Keep& keep, holder_string_change& out) {
  static const jclass set = global_class(env, "team/holder/android/contract/Change$Set");
  static const jclass clear = global_class(env, "team/holder/android/contract/Change$Clear");
  static const jfieldID value = env->GetFieldID(set, "value", "Ljava/lang/Object;");
  out = holder_string_change{};
  if (change && env->IsInstanceOf(change, set)) {
    jobject text = env->GetObjectField(change, value);
    const bool converted = text && c_text(env, static_cast<jstring>(text), keep, out.value);
    if (text) env->DeleteLocalRef(text);
    if (!converted) {
      if (!env->ExceptionCheck()) fail(env, "a set change needs a value");
      return false;
    }
    out.change = HOLDER_SET;
  } else if (change && env->IsInstanceOf(change, clear)) {
    out.change = HOLDER_CLEAR;
  } else {
    out.change = HOLDER_KEEP;
  }
  return true;
}

// PlanStatus, from its C value, which counts from 1.
jobject to_java_holder_plan_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PlanStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/PlanStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// TokenKind, from its C value, which counts from 1.
jobject to_java_holder_token_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TokenKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/TokenKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// TokenizationScheme, from its C value, which counts from 1.
jobject to_java_holder_tokenization_scheme(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TokenizationScheme");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/TokenizationScheme;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ProjectStorageLocationProvider, from its C value, which counts from 1.
jobject to_java_holder_project_storage_location_provider(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectStorageLocationProvider");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ProjectStorageLocationProvider;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// CardBreadcrumbKind, from its C value, which counts from 1.
jobject to_java_holder_card_breadcrumb_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardBreadcrumbKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/CardBreadcrumbKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// CardReferenceResolveDataStatus, from its C value, which counts from 1.
jobject to_java_holder_card_reference_resolve_data_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardReferenceResolveDataStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/CardReferenceResolveDataStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// LinkSourceType, from its C value, which counts from 1.
jobject to_java_holder_link_source_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/LinkSourceType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/LinkSourceType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// LinkTargetType, from its C value, which counts from 1.
jobject to_java_holder_link_target_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/LinkTargetType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/LinkTargetType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// MilestonePersonRole, from its C value, which counts from 1.
jobject to_java_holder_milestone_person_role(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestonePersonRole");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/MilestonePersonRole;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// MilestoneResolutionOutcome, from its C value, which counts from 1.
jobject to_java_holder_milestone_resolution_outcome(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestoneResolutionOutcome");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/MilestoneResolutionOutcome;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// AssetPlacementEncoding, from its C value, which counts from 1.
jobject to_java_holder_asset_placement_encoding(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AssetPlacementEncoding");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/AssetPlacementEncoding;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ProjectPrivacyMode, from its C value, which counts from 1.
jobject to_java_holder_project_privacy_mode(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectPrivacyMode");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ProjectPrivacyMode;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// MissingProjectReason, from its C value, which counts from 1.
jobject to_java_holder_missing_project_reason(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MissingProjectReason");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/MissingProjectReason;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ProjectEncryptionCheckPrivacyMode, from its C value, which counts from 1.
jobject to_java_holder_project_encryption_check_privacy_mode(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectEncryptionCheckPrivacyMode");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ProjectEncryptionCheckPrivacyMode;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// RecoverySnapshotLinkTargetType, from its C value, which counts from 1.
jobject to_java_holder_recovery_snapshot_link_target_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotLinkTargetType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/RecoverySnapshotLinkTargetType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// RecoverySnapshotPlacementEncoding, from its C value, which counts from 1.
jobject to_java_holder_recovery_snapshot_placement_encoding(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotPlacementEncoding");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/RecoverySnapshotPlacementEncoding;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// RecoverySnapshotLocationProvider, from its C value, which counts from 1.
jobject to_java_holder_recovery_snapshot_location_provider(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotLocationProvider");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/RecoverySnapshotLocationProvider;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// RecoverySnapshotCardPrivacyMode, from its C value, which counts from 1.
jobject to_java_holder_recovery_snapshot_card_privacy_mode(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotCardPrivacyMode");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/RecoverySnapshotCardPrivacyMode;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// RecoveryTokenGlobalImportResultPullStatus, from its C value, which counts from 1.
jobject to_java_holder_recovery_token_global_import_result_pull_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoveryTokenGlobalImportResultPullStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/RecoveryTokenGlobalImportResultPullStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// HolderMessageSummaryType, from its C value, which counts from 1.
jobject to_java_holder_holder_message_summary_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HolderMessageSummaryType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/HolderMessageSummaryType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// DeviceRequestReadingStatus, from its C value, which counts from 1.
jobject to_java_holder_device_request_reading_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestReadingStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/DeviceRequestReadingStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// DeviceRequestVerdictDecision, from its C value, which counts from 1.
jobject to_java_holder_device_request_verdict_decision(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestVerdictDecision");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/DeviceRequestVerdictDecision;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// PullClashKind, from its C value, which counts from 1.
jobject to_java_holder_pull_clash_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PullClashKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/PullClashKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// PullClashKept, from its C value, which counts from 1.
jobject to_java_holder_pull_clash_kept(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PullClashKept");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/PullClashKept;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ConflictComparisonOriginalEditedOn, from its C value, which counts from 1.
jobject to_java_holder_conflict_comparison_original_edited_on(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictComparisonOriginalEditedOn");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ConflictComparisonOriginalEditedOn;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ConflictComparisonCopyEditedOn, from its C value, which counts from 1.
jobject to_java_holder_conflict_comparison_copy_edited_on(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictComparisonCopyEditedOn");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ConflictComparisonCopyEditedOn;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// PullPhaseStatus, from its C value, which counts from 1.
jobject to_java_holder_pull_phase_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PullPhaseStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/PullPhaseStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// PushPhaseStatus, from its C value, which counts from 1.
jobject to_java_holder_push_phase_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PushPhaseStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/PushPhaseStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// SyncResultStatus, from its C value, which counts from 1.
jobject to_java_holder_sync_result_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SyncResultStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/SyncResultStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// RemoteTestResultStatus, from its C value, which counts from 1.
jobject to_java_holder_remote_test_result_status(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RemoteTestResultStatus");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/RemoteTestResultStatus;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// HistoryAttributionState, from its C value, which counts from 1.
jobject to_java_holder_history_attribution_state(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HistoryAttributionState");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/HistoryAttributionState;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// HistoryAffectedObjectKind, from its C value, which counts from 1.
jobject to_java_holder_history_affected_object_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HistoryAffectedObjectKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/HistoryAffectedObjectKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// MyCommitAuthorMode, from its C value, which counts from 1.
jobject to_java_holder_my_commit_author_mode(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MyCommitAuthorMode");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/MyCommitAuthorMode;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// MyCommitAuthorSource, from its C value, which counts from 1.
jobject to_java_holder_my_commit_author_source(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MyCommitAuthorSource");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/MyCommitAuthorSource;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimReferenceObjectType, from its C value, which counts from 1.
jobject to_java_holder_claim_reference_object_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimReferenceObjectType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimReferenceObjectType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimTextKind, from its C value, which counts from 1.
jobject to_java_holder_claim_text_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimTextKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimTextKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimAccountKind, from its C value, which counts from 1.
jobject to_java_holder_claim_account_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimAccountKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimAccountKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimAccountIdentifierType, from its C value, which counts from 1.
jobject to_java_holder_claim_account_identifier_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimAccountIdentifierType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimAccountIdentifierType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimRelationshipKind, from its C value, which counts from 1.
jobject to_java_holder_claim_relationship_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimRelationshipKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimRelationshipKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimFromKind, from its C value, which counts from 1.
jobject to_java_holder_claim_from_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimFromKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimFromKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// ClaimUntilKind, from its C value, which counts from 1.
jobject to_java_holder_claim_until_kind(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimUntilKind");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/ClaimUntilKind;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// GitContributorState, from its C value, which counts from 1.
jobject to_java_holder_git_contributor_state(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitContributorState");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/GitContributorState;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// GitAuthorResolutionState, from its C value, which counts from 1.
jobject to_java_holder_git_author_resolution_state(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorResolutionState");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/GitAuthorResolutionState;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// GitAuthorResolutionReason, from its C value, which counts from 1.
jobject to_java_holder_git_author_resolution_reason(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorResolutionReason");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/GitAuthorResolutionReason;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// IdentityMatchState, from its C value, which counts from 1.
jobject to_java_holder_identity_match_state(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityMatchState");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/IdentityMatchState;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// TrashItemType, from its C value, which counts from 1.
jobject to_java_holder_trash_item_type(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TrashItemType");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/TrashItemType;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// SuggestedTagFoundBy, from its C value, which counts from 1.
jobject to_java_holder_suggested_tag_found_by(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SuggestedTagFoundBy");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/SuggestedTagFoundBy;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

// SuggestedLinkFoundBy, from its C value, which counts from 1.
jobject to_java_holder_suggested_link_found_by(JNIEnv* env, int value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SuggestedLinkFoundBy");
  static const jmethodID values = env->GetStaticMethodID(type, "values", "()[Lteam/holder/android/contract/SuggestedLinkFoundBy;");
  auto entries = static_cast<jobjectArray>(env->CallStaticObjectMethod(type, values));
  if (!entries) return nullptr;
  jobject entry = env->GetObjectArrayElement(entries, value - 1);
  env->DeleteLocalRef(entries);
  return entry;
}

jobject to_java_holder_core_version(JNIEnv* env, const holder_core_version& value);
jobject to_java_holder_database_rebuild_report(JNIEnv* env, const holder_database_rebuild_report& value);
jobject to_java_holder_plan(JNIEnv* env, const holder_plan& value);
jobject to_java_holder_token(JNIEnv* env, const holder_token& value);
jobject to_java_holder_span(JNIEnv* env, const holder_span& value);
bool from_java_holder_span(JNIEnv* env, jobject object, holder_span& out, Keep& keep);
jobject to_java_holder_tokenization(JNIEnv* env, const holder_tokenization& value);
jobject to_java_holder_segmentation(JNIEnv* env, const holder_segmentation& value);
bool from_java_holder_segmentation(JNIEnv* env, jobject object, holder_segmentation& out, Keep& keep);
jobject to_java_holder_merged_text(JNIEnv* env, const holder_merged_text& value);
jobject to_java_holder_keyphrase(JNIEnv* env, const holder_keyphrase& value);
jobject to_java_holder_keyphrases(JNIEnv* env, const holder_keyphrases& value);
jobject to_java_holder_project_storage_location(JNIEnv* env, const holder_project_storage_location& value);
jobject to_java_holder_storage_location_list(JNIEnv* env, const holder_storage_location_list& value);
jobject to_java_holder_location_delete_result(JNIEnv* env, const holder_location_delete_result& value);
jobject to_java_holder_tag_occurrence(JNIEnv* env, const holder_tag_occurrence& value);
jobject to_java_holder_card_prompt(JNIEnv* env, const holder_card_prompt& value);
jobject to_java_holder_card(JNIEnv* env, const holder_card& value);
jobject to_java_holder_card_metadata(JNIEnv* env, const holder_card_metadata& value);
jobject to_java_holder_card_breadcrumb(JNIEnv* env, const holder_card_breadcrumb& value);
jobject to_java_holder_card_summary(JNIEnv* env, const holder_card_summary& value);
jobject to_java_holder_card_neighbours(JNIEnv* env, const holder_card_neighbours& value);
jobject to_java_holder_card_reference_candidate(JNIEnv* env, const holder_card_reference_candidate& value);
jobject to_java_holder_card_reference_resolve_data(JNIEnv* env, const holder_card_reference_resolve_data& value);
jobject to_java_holder_card_reference_candidate_page(JNIEnv* env, const holder_card_reference_candidate_page& value);
jobject to_java_holder_card_list_item(JNIEnv* env, const holder_card_list_item& value);
jobject to_java_holder_card_list_item_page(JNIEnv* env, const holder_card_list_item_page& value);
jobject to_java_holder_kept_card_versions(JNIEnv* env, const holder_kept_card_versions& value);
jobject to_java_holder_moved_card(JNIEnv* env, const holder_moved_card& value);
jobject to_java_holder_cards_moved(JNIEnv* env, const holder_cards_moved& value);
jobject to_java_holder_tag_count(JNIEnv* env, const holder_tag_count& value);
jobject to_java_holder_link_kind_labels(JNIEnv* env, const holder_link_kind_labels& value);
jobject to_java_holder_link(JNIEnv* env, const holder_link& value);
jobject to_java_holder_milestone_date(JNIEnv* env, const holder_milestone_date& value);
bool from_java_holder_milestone_date(JNIEnv* env, jobject object, holder_milestone_date& out, Keep& keep);
jobject to_java_holder_milestone_person(JNIEnv* env, const holder_milestone_person& value);
bool from_java_holder_milestone_person(JNIEnv* env, jobject object, holder_milestone_person& out, Keep& keep);
jobject to_java_holder_milestone_resolution(JNIEnv* env, const holder_milestone_resolution& value);
bool from_java_holder_milestone_resolution(JNIEnv* env, jobject object, holder_milestone_resolution& out, Keep& keep);
jobject to_java_holder_milestone(JNIEnv* env, const holder_milestone& value);
jobject to_java_holder_milestone_page(JNIEnv* env, const holder_milestone_page& value);
jobject to_java_holder_calendar_milestone(JNIEnv* env, const holder_calendar_milestone& value);
jobject to_java_holder_calendar(JNIEnv* env, const holder_calendar& value);
jobject to_java_holder_asset_import(JNIEnv* env, const holder_asset_import& value);
jobject to_java_holder_asset_file(JNIEnv* env, const holder_asset_file& value);
jobject to_java_holder_asset_placement(JNIEnv* env, const holder_asset_placement& value);
jobject to_java_holder_resource_asset(JNIEnv* env, const holder_resource_asset& value);
jobject to_java_holder_resource(JNIEnv* env, const holder_resource& value);
jobject to_java_holder_document_revision(JNIEnv* env, const holder_document_revision& value);
bool from_java_holder_document_revision(JNIEnv* env, jobject object, holder_document_revision& out, Keep& keep);
jobject to_java_holder_translation_page(JNIEnv* env, const holder_translation_page& value);
bool from_java_holder_translation_page(JNIEnv* env, jobject object, holder_translation_page& out, Keep& keep);
jobject to_java_holder_translation_provenance(JNIEnv* env, const holder_translation_provenance& value);
bool from_java_holder_translation_provenance(JNIEnv* env, jobject object, holder_translation_provenance& out, Keep& keep);
jobject to_java_holder_translation(JNIEnv* env, const holder_translation& value);
jobject to_java_holder_translation_reference(JNIEnv* env, const holder_translation_reference& value);
jobject to_java_holder_extraction_save_result(JNIEnv* env, const holder_extraction_save_result& value);
jobject to_java_holder_ocr_page(JNIEnv* env, const holder_ocr_page& value);
bool from_java_holder_ocr_page(JNIEnv* env, jobject object, holder_ocr_page& out, Keep& keep);
jobject to_java_holder_deferred_pdf_ocr(JNIEnv* env, const holder_deferred_pdf_ocr& value);
jobject to_java_holder_extraction_page(JNIEnv* env, const holder_extraction_page& value);
bool from_java_holder_extraction_page(JNIEnv* env, jobject object, holder_extraction_page& out, Keep& keep);
jobject to_java_holder_pinned_extraction(JNIEnv* env, const holder_pinned_extraction& value);
jobject to_java_holder_automatic_translation_source(JNIEnv* env, const holder_automatic_translation_source& value);
jobject to_java_holder_automatic_translation_save(JNIEnv* env, const holder_automatic_translation_save& value);
jobject to_java_holder_attachment_translation(JNIEnv* env, const holder_attachment_translation& value);
jobject to_java_holder_attachment_summary(JNIEnv* env, const holder_attachment_summary& value);
jobject to_java_holder_extraction_source(JNIEnv* env, const holder_extraction_source& value);
bool from_java_holder_extraction_source(JNIEnv* env, jobject object, holder_extraction_source& out, Keep& keep);
jobject to_java_holder_extraction_provenance(JNIEnv* env, const holder_extraction_provenance& value);
bool from_java_holder_extraction_provenance(JNIEnv* env, jobject object, holder_extraction_provenance& out, Keep& keep);
jobject to_java_holder_document_title(JNIEnv* env, const holder_document_title& value);
jobject to_java_holder_extraction(JNIEnv* env, const holder_extraction& value);
jobject to_java_holder_ocr_provenance(JNIEnv* env, const holder_ocr_provenance& value);
bool from_java_holder_ocr_provenance(JNIEnv* env, jobject object, holder_ocr_provenance& out, Keep& keep);
jobject to_java_holder_project(JNIEnv* env, const holder_project& value);
jobject to_java_holder_home_project(JNIEnv* env, const holder_home_project& value);
jobject to_java_holder_project_list_item(JNIEnv* env, const holder_project_list_item& value);
jobject to_java_holder_project_card_activity(JNIEnv* env, const holder_project_card_activity& value);
jobject to_java_holder_missing_project(JNIEnv* env, const holder_missing_project& value);
jobject to_java_holder_project_settings(JNIEnv* env, const holder_project_settings& value);
jobject to_java_holder_project_device(JNIEnv* env, const holder_project_device& value);
bool from_java_holder_project_device(JNIEnv* env, jobject object, holder_project_device& out, Keep& keep);
jobject to_java_holder_encryption_safety_check(JNIEnv* env, const holder_encryption_safety_check& value);
jobject to_java_holder_project_encryption_check(JNIEnv* env, const holder_project_encryption_check& value);
jobject to_java_holder_hierarchy_repair_move(JNIEnv* env, const holder_hierarchy_repair_move& value);
jobject to_java_holder_hierarchy_repair(JNIEnv* env, const holder_hierarchy_repair& value);
jobject to_java_holder_rebuild_result(JNIEnv* env, const holder_rebuild_result& value);
jobject to_java_holder_reindex_result(JNIEnv* env, const holder_reindex_result& value);
jobject to_java_holder_recovery_snapshot_link(JNIEnv* env, const holder_recovery_snapshot_link& value);
jobject to_java_holder_recovery_snapshot_milestone(JNIEnv* env, const holder_recovery_snapshot_milestone& value);
jobject to_java_holder_recovery_snapshot_placement(JNIEnv* env, const holder_recovery_snapshot_placement& value);
jobject to_java_holder_recovery_snapshot_asset(JNIEnv* env, const holder_recovery_snapshot_asset& value);
jobject to_java_holder_recovery_snapshot_resource(JNIEnv* env, const holder_recovery_snapshot_resource& value);
jobject to_java_holder_recovery_snapshot_location(JNIEnv* env, const holder_recovery_snapshot_location& value);
jobject to_java_holder_recovery_snapshot_card(JNIEnv* env, const holder_recovery_snapshot_card& value);
jobject to_java_holder_recovery_snapshot_page(JNIEnv* env, const holder_recovery_snapshot_page& value);
jobject to_java_holder_restored_backup(JNIEnv* env, const holder_restored_backup& value);
jobject to_java_holder_generated_password(JNIEnv* env, const holder_generated_password& value);
jobject to_java_holder_project_recovery_token_export_result(JNIEnv* env, const holder_project_recovery_token_export_result& value);
jobject to_java_holder_project_recovery_token_import_result(JNIEnv* env, const holder_project_recovery_token_import_result& value);
jobject to_java_holder_recovery_token_global_import_result(JNIEnv* env, const holder_recovery_token_global_import_result& value);
jobject to_java_holder_device_request(JNIEnv* env, const holder_device_request& value);
bool from_java_holder_device_request(JNIEnv* env, jobject object, holder_device_request& out, Keep& keep);
jobject to_java_holder_holder_message_summary(JNIEnv* env, const holder_holder_message_summary& value);
jobject to_java_holder_holder_message_file(JNIEnv* env, const holder_holder_message_file& value);
jobject to_java_holder_device_request_reading(JNIEnv* env, const holder_device_request_reading& value);
jobject to_java_holder_device_request_issue_text(JNIEnv* env, const holder_device_request_issue_text& value);
jobject to_java_holder_device_request_verdict(JNIEnv* env, const holder_device_request_verdict& value);
jobject to_java_holder_push_permission(JNIEnv* env, const holder_push_permission& value);
jobject to_java_holder_device_key_description(JNIEnv* env, const holder_device_key_description& value);
jobject to_java_holder_device_key_owner(JNIEnv* env, const holder_device_key_owner& value);
jobject to_java_holder_pull_clash(JNIEnv* env, const holder_pull_clash& value);
jobject to_java_holder_last_pull_changes(JNIEnv* env, const holder_last_pull_changes& value);
jobject to_java_holder_conflict_copy(JNIEnv* env, const holder_conflict_copy& value);
jobject to_java_holder_sync_state(JNIEnv* env, const holder_sync_state& value);
jobject to_java_holder_conflict_changed_line(JNIEnv* env, const holder_conflict_changed_line& value);
jobject to_java_holder_conflict_comparison(JNIEnv* env, const holder_conflict_comparison& value);
jobject to_java_holder_conflict_copy_cleanup_review(JNIEnv* env, const holder_conflict_copy_cleanup_review& value);
jobject to_java_holder_conflict_resolution_result(JNIEnv* env, const holder_conflict_resolution_result& value);
jobject to_java_holder_pull_changes(JNIEnv* env, const holder_pull_changes& value);
jobject to_java_holder_pull_phase(JNIEnv* env, const holder_pull_phase& value);
jobject to_java_holder_push_phase(JNIEnv* env, const holder_push_phase& value);
jobject to_java_holder_sync_result(JNIEnv* env, const holder_sync_result& value);
jobject to_java_holder_due_sync_result(JNIEnv* env, const holder_due_sync_result& value);
jobject to_java_holder_cleared_git_locks(JNIEnv* env, const holder_cleared_git_locks& value);
jobject to_java_holder_git_server_key(JNIEnv* env, const holder_git_server_key& value);
jobject to_java_holder_remote_test_result(JNIEnv* env, const holder_remote_test_result& value);
jobject to_java_holder_history_attribution(JNIEnv* env, const holder_history_attribution& value);
jobject to_java_holder_history_author(JNIEnv* env, const holder_history_author& value);
jobject to_java_holder_history_affected_path(JNIEnv* env, const holder_history_affected_path& value);
jobject to_java_holder_history_affected_object(JNIEnv* env, const holder_history_affected_object& value);
jobject to_java_holder_project_activity(JNIEnv* env, const holder_project_activity& value);
jobject to_java_holder_project_history_page(JNIEnv* env, const holder_project_history_page& value);
jobject to_java_holder_card_history_save(JNIEnv* env, const holder_card_history_save& value);
jobject to_java_holder_card_history_entry(JNIEnv* env, const holder_card_history_entry& value);
jobject to_java_holder_card_history_page(JNIEnv* env, const holder_card_history_page& value);
jobject to_java_holder_card_history_version(JNIEnv* env, const holder_card_history_version& value);
jobject to_java_holder_card_history_diff_line(JNIEnv* env, const holder_card_history_diff_line& value);
jobject to_java_holder_card_history_comparison(JNIEnv* env, const holder_card_history_comparison& value);
jobject to_java_holder_card_history_snapshot(JNIEnv* env, const holder_card_history_snapshot& value);
jobject to_java_holder_card_history_restore_result(JNIEnv* env, const holder_card_history_restore_result& value);
jobject to_java_holder_resource_history_revision(JNIEnv* env, const holder_resource_history_revision& value);
jobject to_java_holder_resource_history_page(JNIEnv* env, const holder_resource_history_page& value);
jobject to_java_holder_resource_history_metadata(JNIEnv* env, const holder_resource_history_metadata& value);
jobject to_java_holder_resource_history_snapshot(JNIEnv* env, const holder_resource_history_snapshot& value);
jobject to_java_holder_resource_history_restore_result(JNIEnv* env, const holder_resource_history_restore_result& value);
jobject to_java_holder_my_identity(JNIEnv* env, const holder_my_identity& value);
jobject to_java_holder_my_commit_author(JNIEnv* env, const holder_my_commit_author& value);
jobject to_java_holder_identity(JNIEnv* env, const holder_identity& value);
jobject to_java_holder_identity_page(JNIEnv* env, const holder_identity_page& value);
jobject to_java_holder_identity_name_match(JNIEnv* env, const holder_identity_name_match& value);
jobject to_java_holder_identity_card_match(JNIEnv* env, const holder_identity_card_match& value);
jobject to_java_holder_identity_search_hit(JNIEnv* env, const holder_identity_search_hit& value);
jobject to_java_holder_identity_search_hit_page(JNIEnv* env, const holder_identity_search_hit_page& value);
jobject to_java_holder_briefing_card(JNIEnv* env, const holder_briefing_card& value);
jobject to_java_holder_briefing_resource(JNIEnv* env, const holder_briefing_resource& value);
jobject to_java_holder_identity_briefing(JNIEnv* env, const holder_identity_briefing& value);
jobject to_java_holder_claim_reference(JNIEnv* env, const holder_claim_reference& value);
bool from_java_holder_claim_reference(JNIEnv* env, jobject object, holder_claim_reference& out, Keep& keep);
jobject to_java_holder_claim_text(JNIEnv* env, const holder_claim_text& value);
bool from_java_holder_claim_text(JNIEnv* env, jobject object, holder_claim_text& out, Keep& keep);
jobject to_java_holder_claim_account(JNIEnv* env, const holder_claim_account& value);
bool from_java_holder_claim_account(JNIEnv* env, jobject object, holder_claim_account& out, Keep& keep);
jobject to_java_holder_claim_relationship(JNIEnv* env, const holder_claim_relationship& value);
bool from_java_holder_claim_relationship(JNIEnv* env, jobject object, holder_claim_relationship& out, Keep& keep);
jobject to_java_holder_claim_from(JNIEnv* env, const holder_claim_from& value);
bool from_java_holder_claim_from(JNIEnv* env, jobject object, holder_claim_from& out, Keep& keep);
jobject to_java_holder_claim_until(JNIEnv* env, const holder_claim_until& value);
bool from_java_holder_claim_until(JNIEnv* env, jobject object, holder_claim_until& out, Keep& keep);
jobject to_java_holder_claim(JNIEnv* env, const holder_claim& value);
jobject to_java_holder_claim_page(JNIEnv* env, const holder_claim_page& value);
jobject to_java_holder_git_author_observation(JNIEnv* env, const holder_git_author_observation& value);
jobject to_java_holder_git_author_observation_page(JNIEnv* env, const holder_git_author_observation_page& value);
jobject to_java_holder_git_contributor_author(JNIEnv* env, const holder_git_contributor_author& value);
jobject to_java_holder_git_contributor(JNIEnv* env, const holder_git_contributor& value);
jobject to_java_holder_git_contributor_page(JNIEnv* env, const holder_git_contributor_page& value);
jobject to_java_holder_git_author_review_result(JNIEnv* env, const holder_git_author_review_result& value);
jobject to_java_holder_git_author_resolution(JNIEnv* env, const holder_git_author_resolution& value);
jobject to_java_holder_identity_match(JNIEnv* env, const holder_identity_match& value);
jobject to_java_holder_identity_group(JNIEnv* env, const holder_identity_group& value);
jobject to_java_holder_trash_item(JNIEnv* env, const holder_trash_item& value);
jobject to_java_holder_trash_empty_result(JNIEnv* env, const holder_trash_empty_result& value);
jobject to_java_holder_trash_delete_result(JNIEnv* env, const holder_trash_delete_result& value);
jobject to_java_holder_search_card(JNIEnv* env, const holder_search_card& value);
jobject to_java_holder_search_message(JNIEnv* env, const holder_search_message& value);
jobject to_java_holder_search_resource(JNIEnv* env, const holder_search_resource& value);
jobject to_java_holder_search_pdf_page(JNIEnv* env, const holder_search_pdf_page& value);
jobject to_java_holder_search_text_range(JNIEnv* env, const holder_search_text_range& value);
jobject to_java_holder_search_pdf_match(JNIEnv* env, const holder_search_pdf_match& value);
jobject to_java_holder_term_statistic(JNIEnv* env, const holder_term_statistic& value);
jobject to_java_holder_term_statistics(JNIEnv* env, const holder_term_statistics& value);
jobject to_java_holder_card_keyphrase(JNIEnv* env, const holder_card_keyphrase& value);
jobject to_java_holder_card_keyphrases(JNIEnv* env, const holder_card_keyphrases& value);
jobject to_java_holder_similar_card(JNIEnv* env, const holder_similar_card& value);
jobject to_java_holder_similar_cards(JNIEnv* env, const holder_similar_cards& value);
jobject to_java_holder_suggested_tag(JNIEnv* env, const holder_suggested_tag& value);
jobject to_java_holder_suggested_link(JNIEnv* env, const holder_suggested_link& value);
jobject to_java_holder_card_connections(JNIEnv* env, const holder_card_connections& value);
jobject to_java_holder_home_device(JNIEnv* env, const holder_home_device& value);
jobject to_java_holder_home_to_join(JNIEnv* env, const holder_home_to_join& value);
jobject to_java_holder_home_join_progress(JNIEnv* env, const holder_home_join_progress& value);
bool from_java_holder_language_sample(JNIEnv* env, jobject object, holder_language_sample& out, Keep& keep);
bool from_java_holder_source_language(JNIEnv* env, jobject object, holder_source_language& out, Keep& keep);
bool from_java_holder_ocr_configuration(JNIEnv* env, jobject object, holder_ocr_configuration& out, Keep& keep);
bool from_java_holder_usable_title(JNIEnv* env, jobject object, holder_usable_title& out, Keep& keep);
bool from_java_holder_source_text_available(JNIEnv* env, jobject object, holder_source_text_available& out, Keep& keep);
bool from_java_holder_ready_model(JNIEnv* env, jobject object, holder_ready_model& out, Keep& keep);
bool from_java_holder_state(JNIEnv* env, jobject object, holder_state& out, Keep& keep);
bool from_java_holder_known(JNIEnv* env, jobject object, holder_known& out, Keep& keep);
bool from_java_holder_condition(JNIEnv* env, jobject object, holder_condition& out, Keep& keep);
bool from_java_holder_goal(JNIEnv* env, jobject object, holder_goal& out, Keep& keep);
bool from_java_holder_observe(JNIEnv* env, jobject object, holder_observe& out, Keep& keep);
bool from_java_holder_effect(JNIEnv* env, jobject object, holder_effect& out, Keep& keep);
bool from_java_holder_action(JNIEnv* env, jobject object, holder_action& out, Keep& keep);
bool from_java_holder_planning_request(JNIEnv* env, jobject object, holder_planning_request& out, Keep& keep);
bool from_java_holder_tokenize_request(JNIEnv* env, jobject object, holder_tokenize_request& out, Keep& keep);
bool from_java_holder_segment_request(JNIEnv* env, jobject object, holder_segment_request& out, Keep& keep);
bool from_java_holder_merge_text_request(JNIEnv* env, jobject object, holder_merge_text_request& out, Keep& keep);
bool from_java_holder_keyphrase_request(JNIEnv* env, jobject object, holder_keyphrase_request& out, Keep& keep);
bool from_java_holder_new_storage_location(JNIEnv* env, jobject object, holder_new_storage_location& out, Keep& keep);
bool from_java_holder_storage_location_update(JNIEnv* env, jobject object, holder_storage_location_update& out, Keep& keep);
bool from_java_holder_card_reference_resolve_request(JNIEnv* env, jobject object, holder_card_reference_resolve_request& out, Keep& keep);
bool from_java_holder_card_reference_candidates_request(JNIEnv* env, jobject object, holder_card_reference_candidates_request& out, Keep& keep);
bool from_java_holder_new_card(JNIEnv* env, jobject object, holder_new_card& out, Keep& keep);
bool from_java_holder_card_update(JNIEnv* env, jobject object, holder_card_update& out, Keep& keep);
bool from_java_holder_card_version_to_keep(JNIEnv* env, jobject object, holder_card_version_to_keep& out, Keep& keep);
bool from_java_holder_card_move(JNIEnv* env, jobject object, holder_card_move& out, Keep& keep);
bool from_java_holder_card_move_to_project(JNIEnv* env, jobject object, holder_card_move_to_project& out, Keep& keep);
bool from_java_holder_new_link(JNIEnv* env, jobject object, holder_new_link& out, Keep& keep);
bool from_java_holder_new_milestone(JNIEnv* env, jobject object, holder_new_milestone& out, Keep& keep);
bool from_java_holder_milestone_update(JNIEnv* env, jobject object, holder_milestone_update& out, Keep& keep);
bool from_java_holder_asset_import_request(JNIEnv* env, jobject object, holder_asset_import_request& out, Keep& keep);
bool from_java_holder_new_resource(JNIEnv* env, jobject object, holder_new_resource& out, Keep& keep);
bool from_java_holder_resource_update(JNIEnv* env, jobject object, holder_resource_update& out, Keep& keep);
bool from_java_holder_new_translation(JNIEnv* env, jobject object, holder_new_translation& out, Keep& keep);
bool from_java_holder_automatic_extraction(JNIEnv* env, jobject object, holder_automatic_extraction& out, Keep& keep);
bool from_java_holder_new_project(JNIEnv* env, jobject object, holder_new_project& out, Keep& keep);
bool from_java_holder_project_update(JNIEnv* env, jobject object, holder_project_update& out, Keep& keep);
bool from_java_holder_project_settings_update(JNIEnv* env, jobject object, holder_project_settings_update& out, Keep& keep);
bool from_java_holder_hierarchy_repair_request(JNIEnv* env, jobject object, holder_hierarchy_repair_request& out, Keep& keep);
bool from_java_holder_rebuild_request(JNIEnv* env, jobject object, holder_rebuild_request& out, Keep& keep);
bool from_java_holder_recovery_snapshot_restore(JNIEnv* env, jobject object, holder_recovery_snapshot_restore& out, Keep& keep);
bool from_java_holder_backup_restore(JNIEnv* env, jobject object, holder_backup_restore& out, Keep& keep);
bool from_java_holder_recovery_token_export_request(JNIEnv* env, jobject object, holder_recovery_token_export_request& out, Keep& keep);
bool from_java_holder_recovery_token_import_request(JNIEnv* env, jobject object, holder_recovery_token_import_request& out, Keep& keep);
bool from_java_holder_holder_message_read(JNIEnv* env, jobject object, holder_holder_message_read& out, Keep& keep);
bool from_java_holder_device_request_message_request(JNIEnv* env, jobject object, holder_device_request_message_request& out, Keep& keep);
bool from_java_holder_device_request_text(JNIEnv* env, jobject object, holder_device_request_text& out, Keep& keep);
bool from_java_holder_device_request_issue(JNIEnv* env, jobject object, holder_device_request_issue& out, Keep& keep);
bool from_java_holder_device_request_check(JNIEnv* env, jobject object, holder_device_request_check& out, Keep& keep);
bool from_java_holder_git_host_account(JNIEnv* env, jobject object, holder_git_host_account& out, Keep& keep);
bool from_java_holder_device_key_description_request(JNIEnv* env, jobject object, holder_device_key_description_request& out, Keep& keep);
bool from_java_holder_repository_device_key(JNIEnv* env, jobject object, holder_repository_device_key& out, Keep& keep);
bool from_java_holder_repository_device_keys(JNIEnv* env, jobject object, holder_repository_device_keys& out, Keep& keep);
bool from_java_holder_leftover_device_key_search(JNIEnv* env, jobject object, holder_leftover_device_key_search& out, Keep& keep);
bool from_java_holder_conflict_resolution(JNIEnv* env, jobject object, holder_conflict_resolution& out, Keep& keep);
bool from_java_holder_separate_conflict_copy_request(JNIEnv* env, jobject object, holder_separate_conflict_copy_request& out, Keep& keep);
bool from_java_holder_conflict_copy_link_target(JNIEnv* env, jobject object, holder_conflict_copy_link_target& out, Keep& keep);
bool from_java_holder_conflict_copy_milestone_choice(JNIEnv* env, jobject object, holder_conflict_copy_milestone_choice& out, Keep& keep);
bool from_java_holder_conflict_copy_tag_choice(JNIEnv* env, jobject object, holder_conflict_copy_tag_choice& out, Keep& keep);
bool from_java_holder_conflict_copy_child_choice(JNIEnv* env, jobject object, holder_conflict_copy_child_choice& out, Keep& keep);
bool from_java_holder_conflict_copy_backlink_source(JNIEnv* env, jobject object, holder_conflict_copy_backlink_source& out, Keep& keep);
bool from_java_holder_trash_conflict_copy_request(JNIEnv* env, jobject object, holder_trash_conflict_copy_request& out, Keep& keep);
bool from_java_holder_push_options(JNIEnv* env, jobject object, holder_push_options& out, Keep& keep);
bool from_java_holder_remote_test(JNIEnv* env, jobject object, holder_remote_test& out, Keep& keep);
bool from_java_holder_my_identity_choice(JNIEnv* env, jobject object, holder_my_identity_choice& out, Keep& keep);
bool from_java_holder_my_commit_author_choice(JNIEnv* env, jobject object, holder_my_commit_author_choice& out, Keep& keep);
bool from_java_holder_preferred_name(JNIEnv* env, jobject object, holder_preferred_name& out, Keep& keep);
bool from_java_holder_new_claim(JNIEnv* env, jobject object, holder_new_claim& out, Keep& keep);
bool from_java_holder_git_author_confirmation(JNIEnv* env, jobject object, holder_git_author_confirmation& out, Keep& keep);
bool from_java_holder_reviewed_git_author(JNIEnv* env, jobject object, holder_reviewed_git_author& out, Keep& keep);
bool from_java_holder_git_author_review(JNIEnv* env, jobject object, holder_git_author_review& out, Keep& keep);
bool from_java_holder_identity_match_proposal(JNIEnv* env, jobject object, holder_identity_match_proposal& out, Keep& keep);
bool from_java_holder_identity_match_review(JNIEnv* env, jobject object, holder_identity_match_review& out, Keep& keep);
bool from_java_holder_resource_credit(JNIEnv* env, jobject object, holder_resource_credit& out, Keep& keep);
bool from_java_holder_new_resource_attribution(JNIEnv* env, jobject object, holder_new_resource_attribution& out, Keep& keep);
bool from_java_holder_term_statistics_request(JNIEnv* env, jobject object, holder_term_statistics_request& out, Keep& keep);
bool from_java_holder_card_keyphrases_request(JNIEnv* env, jobject object, holder_card_keyphrases_request& out, Keep& keep);
bool from_java_holder_similar_cards_request(JNIEnv* env, jobject object, holder_similar_cards_request& out, Keep& keep);
bool from_java_holder_card_connections_request(JNIEnv* env, jobject object, holder_card_connections_request& out, Keep& keep);
bool from_java_holder_fact(JNIEnv* env, jobject object, holder_fact& out, Keep& keep);
bool from_java_holder_claim_value(JNIEnv* env, jobject object, holder_claim_value& out, Keep& keep);
jobject to_java_holder_claim_value(JNIEnv* env, const holder_claim_value& value);
bool from_java_holder_claim_validity(JNIEnv* env, jobject object, holder_claim_validity& out, Keep& keep);
jobject to_java_holder_claim_validity(JNIEnv* env, const holder_claim_validity& value);
bool from_java_holder_fact(JNIEnv* env, jobject object, holder_fact& out, Keep& keep) {
  static const jclass language_sample = global_class(env, "team/holder/android/contract/LanguageSample");
  if (!language_sample) return false;
  if (env->IsInstanceOf(object, language_sample)) {
    auto* payload = keep.make<holder_language_sample>();
    if (!from_java_holder_language_sample(env, object, *payload, keep)) return false;
    out.tag = HOLDER_FACT_LANGUAGE_SAMPLE;
    out.value.language_sample = payload;
    return true;
  }
  static const jclass source_language = global_class(env, "team/holder/android/contract/SourceLanguage");
  if (!source_language) return false;
  if (env->IsInstanceOf(object, source_language)) {
    auto* payload = keep.make<holder_source_language>();
    if (!from_java_holder_source_language(env, object, *payload, keep)) return false;
    out.tag = HOLDER_FACT_SOURCE_LANGUAGE;
    out.value.source_language = payload;
    return true;
  }
  static const jclass ocr_configuration = global_class(env, "team/holder/android/contract/OcrConfiguration");
  if (!ocr_configuration) return false;
  if (env->IsInstanceOf(object, ocr_configuration)) {
    auto* payload = keep.make<holder_ocr_configuration>();
    if (!from_java_holder_ocr_configuration(env, object, *payload, keep)) return false;
    out.tag = HOLDER_FACT_OCR_CONFIGURATION;
    out.value.ocr_configuration = payload;
    return true;
  }
  static const jclass usable_title = global_class(env, "team/holder/android/contract/UsableTitle");
  if (!usable_title) return false;
  if (env->IsInstanceOf(object, usable_title)) {
    auto* payload = keep.make<holder_usable_title>();
    if (!from_java_holder_usable_title(env, object, *payload, keep)) return false;
    out.tag = HOLDER_FACT_USABLE_TITLE;
    out.value.usable_title = payload;
    return true;
  }
  static const jclass source_text_available = global_class(env, "team/holder/android/contract/SourceTextAvailable");
  if (!source_text_available) return false;
  if (env->IsInstanceOf(object, source_text_available)) {
    auto* payload = keep.make<holder_source_text_available>();
    if (!from_java_holder_source_text_available(env, object, *payload, keep)) return false;
    out.tag = HOLDER_FACT_SOURCE_TEXT_AVAILABLE;
    out.value.source_text_available = payload;
    return true;
  }
  static const jclass ready_model = global_class(env, "team/holder/android/contract/ReadyModel");
  if (!ready_model) return false;
  if (env->IsInstanceOf(object, ready_model)) {
    auto* payload = keep.make<holder_ready_model>();
    if (!from_java_holder_ready_model(env, object, *payload, keep)) return false;
    out.tag = HOLDER_FACT_READY_MODEL;
    out.value.ready_model = payload;
    return true;
  }
  fail(env, "unknown discriminated union variant");
  return false;
}
bool from_java_holder_claim_value(JNIEnv* env, jobject object, holder_claim_value& out, Keep& keep) {
  static const jclass claim_text = global_class(env, "team/holder/android/contract/ClaimText");
  if (!claim_text) return false;
  if (env->IsInstanceOf(object, claim_text)) {
    auto* payload = keep.make<holder_claim_text>();
    if (!from_java_holder_claim_text(env, object, *payload, keep)) return false;
    out.tag = HOLDER_CLAIM_VALUE_CLAIM_TEXT;
    out.value.claim_text = payload;
    return true;
  }
  static const jclass claim_account = global_class(env, "team/holder/android/contract/ClaimAccount");
  if (!claim_account) return false;
  if (env->IsInstanceOf(object, claim_account)) {
    auto* payload = keep.make<holder_claim_account>();
    if (!from_java_holder_claim_account(env, object, *payload, keep)) return false;
    out.tag = HOLDER_CLAIM_VALUE_CLAIM_ACCOUNT;
    out.value.claim_account = payload;
    return true;
  }
  static const jclass claim_relationship = global_class(env, "team/holder/android/contract/ClaimRelationship");
  if (!claim_relationship) return false;
  if (env->IsInstanceOf(object, claim_relationship)) {
    auto* payload = keep.make<holder_claim_relationship>();
    if (!from_java_holder_claim_relationship(env, object, *payload, keep)) return false;
    out.tag = HOLDER_CLAIM_VALUE_CLAIM_RELATIONSHIP;
    out.value.claim_relationship = payload;
    return true;
  }
  fail(env, "unknown discriminated union variant");
  return false;
}
jobject to_java_holder_claim_value(JNIEnv* env, const holder_claim_value& value) {
  switch (value.tag) {
  case HOLDER_CLAIM_VALUE_CLAIM_TEXT:
    return to_java_holder_claim_text(env, *value.value.claim_text);
  case HOLDER_CLAIM_VALUE_CLAIM_ACCOUNT:
    return to_java_holder_claim_account(env, *value.value.claim_account);
  case HOLDER_CLAIM_VALUE_CLAIM_RELATIONSHIP:
    return to_java_holder_claim_relationship(env, *value.value.claim_relationship);
  default:
    fail(env, "unknown discriminated union variant");
    return nullptr;
  }
}
bool from_java_holder_claim_validity(JNIEnv* env, jobject object, holder_claim_validity& out, Keep& keep) {
  static const jclass claim_from = global_class(env, "team/holder/android/contract/ClaimFrom");
  if (!claim_from) return false;
  if (env->IsInstanceOf(object, claim_from)) {
    auto* payload = keep.make<holder_claim_from>();
    if (!from_java_holder_claim_from(env, object, *payload, keep)) return false;
    out.tag = HOLDER_CLAIM_VALIDITY_CLAIM_FROM;
    out.value.claim_from = payload;
    return true;
  }
  static const jclass claim_until = global_class(env, "team/holder/android/contract/ClaimUntil");
  if (!claim_until) return false;
  if (env->IsInstanceOf(object, claim_until)) {
    auto* payload = keep.make<holder_claim_until>();
    if (!from_java_holder_claim_until(env, object, *payload, keep)) return false;
    out.tag = HOLDER_CLAIM_VALIDITY_CLAIM_UNTIL;
    out.value.claim_until = payload;
    return true;
  }
  fail(env, "unknown discriminated union variant");
  return false;
}
jobject to_java_holder_claim_validity(JNIEnv* env, const holder_claim_validity& value) {
  switch (value.tag) {
  case HOLDER_CLAIM_VALIDITY_CLAIM_FROM:
    return to_java_holder_claim_from(env, *value.value.claim_from);
  case HOLDER_CLAIM_VALIDITY_CLAIM_UNTIL:
    return to_java_holder_claim_until(env, *value.value.claim_until);
  default:
    fail(env, "unknown discriminated union variant");
    return nullptr;
  }
}

jobject to_java_holder_core_version(JNIEnv* env, const holder_core_version& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CoreVersion");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;III)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.version));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.major);
  args[2].i = static_cast<jint>(value.minor);
  args[3].i = static_cast<jint>(value.patch);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_database_rebuild_report(JNIEnv* env, const holder_database_rebuild_report& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DatabaseRebuildReport");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ZLjava/lang/String;IIIIIIIIILjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[12] = {};
  args[0].z = static_cast<jboolean>(value.dry_run ? JNI_TRUE : JNI_FALSE);
  args[1].l = locals.add(string(env, value.previous_health));
  if (env->ExceptionCheck()) return nullptr;
  args[2].i = static_cast<jint>(value.projects);
  args[3].i = static_cast<jint>(value.cards);
  args[4].i = static_cast<jint>(value.ai_threads);
  args[5].i = static_cast<jint>(value.ai_messages);
  args[6].i = static_cast<jint>(value.resources);
  args[7].i = static_cast<jint>(value.assets);
  args[8].i = static_cast<jint>(value.placements);
  args[9].i = static_cast<jint>(value.locations);
  args[10].i = static_cast<jint>(value.quarantined_cards);
  args[11].l = locals.add(string(env, value.backup_path));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_plan(JNIEnv* env, const holder_plan& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Plan");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/PlanStatus;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_plan_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.action_ids).items, (value.action_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_token(JNIEnv* env, const holder_token& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Token");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(IILjava/lang/String;Lteam/holder/android/contract/TokenKind;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].i = static_cast<jint>(value.start);
  args[1].i = static_cast<jint>(value.end);
  args[2].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_token_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.normalized));
  if (env->ExceptionCheck()) return nullptr;
  args[5].z = static_cast<jboolean>(value.stopword ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_span(JNIEnv* env, const holder_span& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Span");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(II)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].i = static_cast<jint>(value.start);
  args[1].i = static_cast<jint>(value.end);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_tokenization(JNIEnv* env, const holder_tokenization& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Tokenization");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/TokenizationScheme;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[9] = {};
  args[0].l = locals.add(to_java_holder_tokenization_scheme(env, static_cast<int>(value.scheme)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.stemmer));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.stopwords));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.segmenter));
  if (env->ExceptionCheck()) return nullptr;
  args[5].i = static_cast<jint>(value.version);
  args[6].l = locals.add(string(env, value.unicode_version));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(to_java_list(env, (value.tokens).items, (value.tokens).count, [&](const auto& item) -> jobject { return to_java_holder_token(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add((value.sentences ? to_java_list(env, value.sentences->items, value.sentences->count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_segmentation(JNIEnv* env, const holder_segmentation& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Segmentation");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.segmenter));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.tokens).items, (value.tokens).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.sentences).items, (value.sentences).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_merged_text(JNIEnv* env, const holder_merged_text& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MergedText");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_keyphrase(JNIEnv* env, const holder_keyphrase& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Keyphrase");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;DLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.key));
  if (env->ExceptionCheck()) return nullptr;
  args[2].d = static_cast<jdouble>(value.score);
  args[3].l = locals.add(to_java_list(env, (value.occurrences).items, (value.occurrences).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_keyphrases(JNIEnv* env, const holder_keyphrases& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Keyphrases");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IILjava/lang/String;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.stemmer));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.stopwords));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.segmenter));
  if (env->ExceptionCheck()) return nullptr;
  args[4].i = static_cast<jint>(value.version);
  args[5].i = static_cast<jint>(value.text_version);
  args[6].l = locals.add(string(env, value.unicode_version));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(to_java_list(env, (value.keyphrases).items, (value.keyphrases).count, [&](const auto& item) -> jobject { return to_java_holder_keyphrase(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_storage_location(JNIEnv* env, const holder_project_storage_location& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectStorageLocation");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ProjectStorageLocationProvider;Ljava/util/Map;ZLjava/lang/String;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[9] = {};
  args[0].l = locals.add(string(env, value.location_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_project_storage_location_provider(env, static_cast<int>(value.provider)));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_text_map(env, value.configuration));
  if (env->ExceptionCheck()) return nullptr;
  args[5].z = static_cast<jboolean>(value.bound ? JNI_TRUE : JNI_FALSE);
  args[6].l = locals.add(string(env, value.binding_preview));
  if (env->ExceptionCheck()) return nullptr;
  args[7].j = static_cast<jlong>(value.created_at);
  args[8].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_storage_location_list(JNIEnv* env, const holder_storage_location_list& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/StorageLocationList");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.data).items, (value.data).count, [&](const auto& item) -> jobject { return to_java_holder_project_storage_location(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.preferred_location_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_location_delete_result(JNIEnv* env, const holder_location_delete_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/LocationDeleteResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(string(env, value.location_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_tag_occurrence(JNIEnv* env, const holder_tag_occurrence& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TagOccurrence");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.tag));
  if (env->ExceptionCheck()) return nullptr;
  args[1].j = static_cast<jlong>(value.byte_start);
  args[2].j = static_cast<jlong>(value.byte_end);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_prompt(JNIEnv* env, const holder_card_prompt& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardPrompt");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.prompt));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.provider));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.model));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.outcome));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.failure));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.proposal));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card(JNIEnv* env, const holder_card& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Card");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DJJLjava/lang/Long;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/util/List;Ljava/util/List;Lteam/holder/android/contract/CardPrompt;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[17] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.rel_path));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.parent_card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[5].d = static_cast<jdouble>(value.sort_key);
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  args[8].l = locals.add((value.deleted_at ? box_int64(env, *value.deleted_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(string(env, value.card_type));
  if (env->ExceptionCheck()) return nullptr;
  args[10].l = locals.add(string(env, value.content));
  if (env->ExceptionCheck()) return nullptr;
  args[11].l = locals.add(string(env, value.revision));
  if (env->ExceptionCheck()) return nullptr;
  args[12].l = locals.add(to_java_list(env, (value.tags).items, (value.tags).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[13].l = locals.add(to_java_list(env, (value.tag_occurrences).items, (value.tag_occurrences).count, [&](const auto& item) -> jobject { return to_java_holder_tag_occurrence(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[14].l = locals.add(to_java_list(env, (value.removable_tags).items, (value.removable_tags).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[15].l = locals.add((value.prompted ? to_java_holder_card_prompt(env, *value.prompted) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[16].z = static_cast<jboolean>(value.written_by_ai ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_metadata(JNIEnv* env, const holder_card_metadata& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardMetadata");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DJJLjava/lang/Long;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[10] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.rel_path));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.parent_card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[5].d = static_cast<jdouble>(value.sort_key);
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  args[8].l = locals.add((value.deleted_at ? box_int64(env, *value.deleted_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(string(env, value.card_type));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_breadcrumb(JNIEnv* env, const holder_card_breadcrumb& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardBreadcrumb");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/CardBreadcrumbKind;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_holder_card_breadcrumb_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_summary(JNIEnv* env, const holder_card_summary& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardSummary");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.deleted_at ? box_int64(env, *value.deleted_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_neighbours(JNIEnv* env, const holder_card_neighbours& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardNeighbours");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/CardSummary;Lteam/holder/android/contract/CardSummary;Lteam/holder/android/contract/CardSummary;Lteam/holder/android/contract/CardSummary;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add((value.newer ? to_java_holder_card_summary(env, *value.newer) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add((value.older ? to_java_holder_card_summary(env, *value.older) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.next_sibling ? to_java_holder_card_summary(env, *value.next_sibling) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add((value.previous_sibling ? to_java_holder_card_summary(env, *value.previous_sibling) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_reference_candidate(JNIEnv* env, const holder_card_reference_candidate& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardReferenceCandidate");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.deleted_at ? box_int64(env, *value.deleted_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_reference_resolve_data(JNIEnv* env, const holder_card_reference_resolve_data& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardReferenceResolveData");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/CardReferenceResolveDataStatus;Ljava/lang/String;Lteam/holder/android/contract/CardReferenceCandidate;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(to_java_holder_card_reference_resolve_data_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.match_kind));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.card ? to_java_holder_card_reference_candidate(env, *value.card) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add((value.candidates ? to_java_list(env, value.candidates->items, value.candidates->count, [&](const auto& item) -> jobject { return to_java_holder_card_reference_candidate(env, item); }) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_reference_candidate_page(JNIEnv* env, const holder_card_reference_candidate_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardReferenceCandidatePage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/Integer;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.candidates).items, (value.candidates).count, [&](const auto& item) -> jobject { return to_java_holder_card_reference_candidate(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add((value.next_offset ? box_int32(env, *value.next_offset) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_list_item(JNIEnv* env, const holder_card_list_item& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardListItem");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DJJLjava/lang/Long;Ljava/lang/String;Ljava/lang/Integer;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/CardPrompt;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[14] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.rel_path));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.parent_card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[5].d = static_cast<jdouble>(value.sort_key);
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  args[8].l = locals.add((value.deleted_at ? box_int64(env, *value.deleted_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(string(env, value.card_type));
  if (env->ExceptionCheck()) return nullptr;
  args[10].l = locals.add((value.child_count ? box_int32(env, *value.child_count) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[11].l = locals.add(string(env, value.content));
  if (env->ExceptionCheck()) return nullptr;
  args[12].l = locals.add(string(env, value.revision));
  if (env->ExceptionCheck()) return nullptr;
  args[13].l = locals.add((value.prompted ? to_java_holder_card_prompt(env, *value.prompted) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_list_item_page(JNIEnv* env, const holder_card_list_item_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Page");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_card_list_item(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_kept_card_versions(JNIEnv* env, const holder_kept_card_versions& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/KeptCardVersions");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Card;Lteam/holder/android/contract/Card;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_card(env, value.card));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add((value.copy_card ? to_java_holder_card(env, *value.copy_card) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_moved_card(JNIEnv* env, const holder_moved_card& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MovedCard");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.old_card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.new_card_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_cards_moved(JNIEnv* env, const holder_cards_moved& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardsMoved");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Card;Ljava/util/List;Ljava/util/List;I)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(to_java_holder_card(env, value.card));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.moved).items, (value.moved).count, [&](const auto& item) -> jobject { return to_java_holder_moved_card(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.people_left_behind).items, (value.people_left_behind).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].i = static_cast<jint>(value.text_links_left_behind);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_tag_count(JNIEnv* env, const holder_tag_count& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TagCount");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;I)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.tag));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.card_count);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_link_kind_labels(JNIEnv* env, const holder_link_kind_labels& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/LinkKindLabels");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.forward_label));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.reverse_label));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_link(JNIEnv* env, const holder_link& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Link");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/LinkSourceType;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/LinkTargetType;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[9] = {};
  args[0].l = locals.add(string(env, value.source_project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_link_source_type(env, static_cast<int>(value.source_type)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.source_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.target_project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_holder_link_target_type(env, static_cast<int>(value.target_type)));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.target_id));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[8].j = static_cast<jlong>(value.created_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_milestone_date(JNIEnv* env, const holder_milestone_date& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestoneDate");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.role));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.date));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.datetime));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_milestone_person(JNIEnv* env, const holder_milestone_person& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestonePerson");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/MilestonePersonRole;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_milestone_person_role(env, static_cast<int>(value.role)));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_milestone_resolution(JNIEnv* env, const holder_milestone_resolution& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestoneResolution");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/MilestoneResolutionOutcome;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(to_java_holder_milestone_resolution_outcome(env, static_cast<int>(value.outcome)));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_milestone(JNIEnv* env, const holder_milestone& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Milestone");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/lang/String;Ljava/lang/String;JJLjava/util/List;Lteam/holder/android/contract/MilestoneResolution;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[10] = {};
  args[0].l = locals.add(string(env, value.milestone_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.dates).items, (value.dates).count, [&](const auto& item) -> jobject { return to_java_holder_milestone_date(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.description));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  args[8].l = locals.add(to_java_list(env, (value.people).items, (value.people).count, [&](const auto& item) -> jobject { return to_java_holder_milestone_person(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(to_java_holder_milestone_resolution(env, value.resolution));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_milestone_page(JNIEnv* env, const holder_milestone_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Page");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_calendar_milestone(JNIEnv* env, const holder_calendar_milestone& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CalendarMilestone");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/lang/String;Ljava/lang/String;JJLjava/util/List;Lteam/holder/android/contract/MilestoneResolution;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[11] = {};
  args[0].l = locals.add(string(env, value.milestone_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.dates).items, (value.dates).count, [&](const auto& item) -> jobject { return to_java_holder_milestone_date(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.description));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  args[8].l = locals.add(to_java_list(env, (value.people).items, (value.people).count, [&](const auto& item) -> jobject { return to_java_holder_milestone_person(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(to_java_holder_milestone_resolution(env, value.resolution));
  if (env->ExceptionCheck()) return nullptr;
  args[10].l = locals.add(string(env, value.card_title));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_calendar(JNIEnv* env, const holder_calendar& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Calendar");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_list(env, (value.milestones).items, (value.milestones).count, [&](const auto& item) -> jobject { return to_java_holder_calendar_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.created_cards).items, (value.created_cards).count, [&](const auto& item) -> jobject { return to_java_holder_card_metadata(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.updated_cards).items, (value.updated_cards).count, [&](const auto& item) -> jobject { return to_java_holder_card_metadata(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_asset_import(JNIEnv* env, const holder_asset_import& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AssetImport");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;ZZ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.asset_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].z = static_cast<jboolean>(value.duplicate_reused ? JNI_TRUE : JNI_FALSE);
  args[3].z = static_cast<jboolean>(value.link_created ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_asset_file(JNIEnv* env, const holder_asset_file& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AssetFile");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.path));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.original_filename));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.media_type));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.byte_size);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_asset_placement(JNIEnv* env, const holder_asset_placement& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AssetPlacement");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/AssetPlacementEncoding;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.placement_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.location_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_asset_placement_encoding(env, static_cast<int>(value.encoding)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.stored_byte_size);
  args[4].j = static_cast<jlong>(value.created_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource_asset(JNIEnv* env, const holder_resource_asset& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceAsset");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JLjava/lang/String;Ljava/util/List;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(string(env, value.asset_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.original_filename));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.media_type));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.byte_size);
  args[4].l = locals.add(string(env, value.plaintext_sha256));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.placements).items, (value.placements).count, [&](const auto& item) -> jobject { return to_java_holder_asset_placement(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource(JNIEnv* env, const holder_resource& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Resource");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljava/util/List;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.type));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list_map(env, value.metadata));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.assets).items, (value.assets).count, [&](const auto& item) -> jobject { return to_java_holder_resource_asset(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_document_revision(JNIEnv* env, const holder_document_revision& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DocumentRevision");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.revision_oid));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_translation_page(JNIEnv* env, const holder_translation_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TranslationPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ILjava/lang/String;Ljava/lang/Boolean;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].i = static_cast<jint>(value.source_page_number);
  args[1].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.language_unclassified ? box_bool(env, *value.language_unclassified) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_translation_provenance(JNIEnv* env, const holder_translation_provenance& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TranslationProvenance");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.processor));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.processor_version));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.model));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.instructions));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.source_language));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_translation(JNIEnv* env, const holder_translation& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Translation");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/DocumentRevision;Ljava/lang/String;Ljava/util/List;Lteam/holder/android/contract/TranslationProvenance;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JLjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[10] = {};
  args[0].l = locals.add(to_java_holder_document_revision(env, value.source));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.target_language));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.pages).items, (value.pages).count, [&](const auto& item) -> jobject { return to_java_holder_translation_page(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_translation_provenance(env, value.provenance));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.source_title));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[8].j = static_cast<jlong>(value.created_at);
  args[9].l = locals.add(string(env, value.current_source_title));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_translation_reference(JNIEnv* env, const holder_translation_reference& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TranslationReference");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;JZLjava/lang/Boolean;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.created_at);
  args[3].z = static_cast<jboolean>(value.automatic ? JNI_TRUE : JNI_FALSE);
  args[4].l = locals.add((value.source_is_current ? box_bool(env, *value.source_is_current) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_extraction_save_result(JNIEnv* env, const holder_extraction_save_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionSaveResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].z = static_cast<jboolean>(value.saved ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_ocr_page(JNIEnv* env, const holder_ocr_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/OcrPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(I)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].i = static_cast<jint>(value.page_number);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_deferred_pdf_ocr(JNIEnv* env, const holder_deferred_pdf_ocr& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeferredPdfOcr");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.revision));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.pages).items, (value.pages).count, [&](const auto& item) -> jobject { return to_java_holder_ocr_page(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_extraction_page(JNIEnv* env, const holder_extraction_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ILjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].i = static_cast<jint>(value.page_number);
  args[1].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_pinned_extraction(JNIEnv* env, const holder_pinned_extraction& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PinnedExtraction");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/DocumentRevision;Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_holder_document_revision(env, value.source));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.pages).items, (value.pages).count, [&](const auto& item) -> jobject { return to_java_holder_extraction_page(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_automatic_translation_source(JNIEnv* env, const holder_automatic_translation_source& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AutomaticTranslationSource");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/PinnedExtraction;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add((value.pinned ? to_java_holder_pinned_extraction(env, *value.pinned) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_automatic_translation_save(JNIEnv* env, const holder_automatic_translation_save& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AutomaticTranslationSave");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Translation;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add((value.saved ? to_java_holder_translation(env, *value.saved) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_attachment_translation(JNIEnv* env, const holder_attachment_translation& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AttachmentTranslation");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZLjava/lang/Boolean;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.target_language));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.source_language));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.processor));
  if (env->ExceptionCheck()) return nullptr;
  args[5].z = static_cast<jboolean>(value.automatic ? JNI_TRUE : JNI_FALSE);
  args[6].l = locals.add((value.source_is_current ? box_bool(env, *value.source_is_current) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_attachment_summary(JNIEnv* env, const holder_attachment_summary& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/AttachmentSummary");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Integer;Ljava/lang/String;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.asset_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.file_name));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.media_type));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add((value.page_count ? box_int32(env, *value.page_count) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.extraction_id));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(to_java_list(env, (value.translations).items, (value.translations).count, [&](const auto& item) -> jobject { return to_java_holder_attachment_translation(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_extraction_source(JNIEnv* env, const holder_extraction_source& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionSource");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.asset_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.plaintext_sha256));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_extraction_provenance(JNIEnv* env, const holder_extraction_provenance& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionProvenance");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.operation));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.processor));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.processor_version));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.text_layout));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_document_title(JNIEnv* env, const holder_document_title& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DocumentTitle");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.method));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_extraction(JNIEnv* env, const holder_extraction& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Extraction");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ExtractionSource;Lteam/holder/android/contract/ExtractionProvenance;Ljava/util/List;JLteam/holder/android/contract/DocumentTitle;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.extraction_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_extraction_source(env, value.source));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_extraction_provenance(env, value.provenance));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.pages).items, (value.pages).count, [&](const auto& item) -> jobject { return to_java_holder_extraction_page(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].j = static_cast<jlong>(value.created_at);
  args[6].l = locals.add((value.title ? to_java_holder_document_title(env, *value.title) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_ocr_provenance(JNIEnv* env, const holder_ocr_provenance& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/OcrProvenance");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.processor_version));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.pages).items, (value.pages).count, [&](const auto& item) -> jobject { return to_java_holder_ocr_page(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project(JNIEnv* env, const holder_project& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Project");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ProjectPrivacyMode;Ljava/lang/String;JJZZ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[11] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.root_path));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.git_remote_url));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.git_provider));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_holder_project_privacy_mode(env, static_cast<int>(value.privacy_mode)));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.project_key_id));
  if (env->ExceptionCheck()) return nullptr;
  args[7].j = static_cast<jlong>(value.created_at);
  args[8].j = static_cast<jlong>(value.updated_at);
  args[9].z = static_cast<jboolean>(value.is_home ? JNI_TRUE : JNI_FALSE);
  args[10].z = static_cast<jboolean>(value.can_be_shared ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_home_project(JNIEnv* env, const holder_home_project& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HomeProject");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Project;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add((value.project ? to_java_holder_project(env, *value.project) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_list_item(JNIEnv* env, const holder_project_list_item& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectListItem");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ProjectPrivacyMode;Ljava/lang/String;JJZZLjava/lang/Integer;Ljava/lang/Integer;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[13] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.root_path));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.git_remote_url));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.git_provider));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_holder_project_privacy_mode(env, static_cast<int>(value.privacy_mode)));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.project_key_id));
  if (env->ExceptionCheck()) return nullptr;
  args[7].j = static_cast<jlong>(value.created_at);
  args[8].j = static_cast<jlong>(value.updated_at);
  args[9].z = static_cast<jboolean>(value.is_home ? JNI_TRUE : JNI_FALSE);
  args[10].z = static_cast<jboolean>(value.can_be_shared ? JNI_TRUE : JNI_FALSE);
  args[11].l = locals.add((value.card_count ? box_int32(env, *value.card_count) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[12].l = locals.add((value.root_card_count ? box_int32(env, *value.root_card_count) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_card_activity(JNIEnv* env, const holder_project_card_activity& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectCardActivity");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;ILjava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.card_count);
  args[2].l = locals.add((value.last_card_change_at ? box_int64(env, *value.last_card_change_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_missing_project(JNIEnv* env, const holder_missing_project& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MissingProject");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/MissingProjectReason;ZLjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_missing_project_reason(env, static_cast<int>(value.reason)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].z = static_cast<jboolean>(value.can_be_opened ? JNI_TRUE : JNI_FALSE);
  args[4].l = locals.add(string(env, value.error));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_settings(JNIEnv* env, const holder_project_settings& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectSettings");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].z = static_cast<jboolean>(value.card_titles_in_git_history ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_device(JNIEnv* env, const holder_project_device& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectDevice");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Long;Ljava/lang/String;Ljava/lang/Integer;JLjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[9] = {};
  args[0].j = static_cast<jlong>(value.deploy_key_id);
  args[1].l = locals.add(string(env, value.key_fingerprint));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.repository));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.device_name));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add((value.host_user_id ? box_int64(env, *value.host_user_id) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.host_login));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add((value.request_number ? box_int32(env, *value.request_number) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[7].j = static_cast<jlong>(value.added_at);
  args[8].l = locals.add(string(env, value.added_by));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_encryption_safety_check(JNIEnv* env, const holder_encryption_safety_check& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/EncryptionSafetyCheck");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ZIILjava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].z = static_cast<jboolean>(value.ok ? JNI_TRUE : JNI_FALSE);
  args[1].i = static_cast<jint>(value.checked_files);
  args[2].i = static_cast<jint>(value.unsafe_files);
  args[3].l = locals.add(to_java_list(env, (value.unsafe_paths).items, (value.unsafe_paths).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.message));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_encryption_check(JNIEnv* env, const holder_project_encryption_check& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectEncryptionCheck");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/ProjectEncryptionCheckPrivacyMode;Lteam/holder/android/contract/EncryptionSafetyCheck;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_project_encryption_check_privacy_mode(env, static_cast<int>(value.privacy_mode)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_encryption_safety_check(env, value.check));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_hierarchy_repair_move(JNIEnv* env, const holder_hierarchy_repair_move& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HierarchyRepairMove");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.parent_card_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_hierarchy_repair(JNIEnv* env, const holder_hierarchy_repair& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HierarchyRepair");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ZLjava/util/List;ILjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].z = static_cast<jboolean>(value.applied ? JNI_TRUE : JNI_FALSE);
  args[1].l = locals.add(to_java_list(env, (value.moved).items, (value.moved).count, [&](const auto& item) -> jobject { return to_java_holder_hierarchy_repair_move(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].i = static_cast<jint>(value.changed_card_count);
  args[3].l = locals.add(to_java_list(env, (value.cycle_card_ids).items, (value.cycle_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_rebuild_result(JNIEnv* env, const holder_rebuild_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RebuildResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;IIII)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.cards);
  args[2].i = static_cast<jint>(value.ai_messages);
  args[3].i = static_cast<jint>(value.ai_threads);
  args[4].i = static_cast<jint>(value.links);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_reindex_result(JNIEnv* env, const holder_reindex_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ReindexResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(string(env, value.message));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_link(JNIEnv* env, const holder_recovery_snapshot_link& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotLink");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/RecoverySnapshotLinkTargetType;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(to_java_holder_recovery_snapshot_link_target_type(env, static_cast<int>(value.target_type)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.target_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.target_project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_milestone(JNIEnv* env, const holder_recovery_snapshot_milestone& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotMilestone");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Lteam/holder/android/contract/MilestoneResolution;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(to_java_list(env, (value.dates).items, (value.dates).count, [&](const auto& item) -> jobject { return to_java_holder_milestone_date(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.description));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.people).items, (value.people).count, [&](const auto& item) -> jobject { return to_java_holder_milestone_person(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_holder_milestone_resolution(env, value.resolution));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_placement(JNIEnv* env, const holder_recovery_snapshot_placement& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotPlacement");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/RecoverySnapshotPlacementEncoding;JLjava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.placement_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.location_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.object_key));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_recovery_snapshot_placement_encoding(env, static_cast<int>(value.encoding)));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.stored_byte_size);
  args[5].l = locals.add(string(env, value.stored_sha256));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.created_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_asset(JNIEnv* env, const holder_recovery_snapshot_asset& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotAsset");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JLjava/lang/String;Ljava/util/List;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(string(env, value.asset_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.original_filename));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.media_type));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.byte_size);
  args[4].l = locals.add(string(env, value.plaintext_sha256));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.placements).items, (value.placements).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_placement(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.created_at);
  args[7].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_resource(JNIEnv* env, const holder_recovery_snapshot_resource& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotResource");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljava/util/List;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.type));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list_map(env, value.metadata));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.assets).items, (value.assets).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_asset(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].j = static_cast<jlong>(value.created_at);
  args[6].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_location(JNIEnv* env, const holder_recovery_snapshot_location& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotLocation");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/RecoverySnapshotLocationProvider;Ljava/util/Map;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.location_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_recovery_snapshot_location_provider(env, static_cast<int>(value.provider)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_text_map(env, value.configuration));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.created_at);
  args[5].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_card(JNIEnv* env, const holder_recovery_snapshot_card& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotCard");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/RecoverySnapshotCardPrivacyMode;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/lang/String;Lteam/holder/android/contract/CardPrompt;Ljava/lang/String;DJJLjava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[18] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.project_name));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_recovery_snapshot_card_privacy_mode(env, static_cast<int>(value.privacy_mode)));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.content));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_list(env, (value.tags).items, (value.tags).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(string(env, value.card_type));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add((value.prompted ? to_java_holder_card_prompt(env, *value.prompted) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(string(env, value.parent_card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[10].d = static_cast<jdouble>(value.sort_key);
  args[11].j = static_cast<jlong>(value.created_at);
  args[12].j = static_cast<jlong>(value.updated_at);
  args[13].l = locals.add(to_java_list(env, (value.links).items, (value.links).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_link(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[14].l = locals.add(to_java_list(env, (value.milestones).items, (value.milestones).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[15].l = locals.add(to_java_list(env, (value.resources).items, (value.resources).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_resource(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[16].l = locals.add(to_java_list(env, (value.locations).items, (value.locations).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_location(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[17].z = static_cast<jboolean>(value.written_by_ai ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_snapshot_page(JNIEnv* env, const holder_recovery_snapshot_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/util/List;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(to_java_list(env, (value.cards).items, (value.cards).count, [&](const auto& item) -> jobject { return to_java_holder_recovery_snapshot_card(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.lines).items, (value.lines).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.commit));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.synced_commit));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_restored_backup(JNIEnv* env, const holder_restored_backup& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RestoredBackup");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Project;I)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_project(env, value.project));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.added_cards);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_generated_password(JNIEnv* env, const holder_generated_password& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GeneratedPassword");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(string(env, value.password));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_recovery_token_export_result(JNIEnv* env, const holder_project_recovery_token_export_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectRecoveryTokenExportResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.key_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.recovery_token));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_recovery_token_import_result(JNIEnv* env, const holder_project_recovery_token_import_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectRecoveryTokenImportResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_recovery_token_global_import_result(JNIEnv* env, const holder_recovery_token_global_import_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoveryTokenGlobalImportResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;ZZZLjava/lang/String;Lteam/holder/android/contract/RecoveryTokenGlobalImportResultPullStatus;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].z = static_cast<jboolean>(value.project_created ? JNI_TRUE : JNI_FALSE);
  args[2].z = static_cast<jboolean>(value.remote_hint_present ? JNI_TRUE : JNI_FALSE);
  args[3].z = static_cast<jboolean>(value.remote_configured ? JNI_TRUE : JNI_FALSE);
  args[4].l = locals.add(string(env, value.remote_error));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_holder_recovery_token_global_import_result_pull_status(env, static_cast<int>(value.pull_status)));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.pull_error));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_device_request(JNIEnv* env, const holder_device_request& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequest");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.public_key));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.device_name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.repository));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_holder_message_summary(JNIEnv* env, const holder_holder_message_summary& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HolderMessageSummary");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/HolderMessageSummaryType;JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/DeviceRequest;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_holder_message_summary_type(env, static_cast<int>(value.type)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.created_at);
  args[3].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.project_name));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.from_device));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add((value.device_request ? to_java_holder_device_request(env, *value.device_request) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_holder_message_file(JNIEnv* env, const holder_holder_message_file& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HolderMessageFile");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.message));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.file_name));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_device_request_reading(JNIEnv* env, const holder_device_request_reading& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestReading");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/DeviceRequestReadingStatus;Lteam/holder/android/contract/DeviceRequest;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_device_request_reading_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add((value.request ? to_java_holder_device_request(env, *value.request) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_device_request_issue_text(JNIEnv* env, const holder_device_request_issue_text& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestIssueText");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.body));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_device_request_verdict(JNIEnv* env, const holder_device_request_verdict& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestVerdict");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/DeviceRequestVerdictDecision;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(to_java_holder_device_request_verdict_decision(env, static_cast<int>(value.decision)));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_push_permission(JNIEnv* env, const holder_push_permission& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PushPermission");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].z = static_cast<jboolean>(value.can_push ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_device_key_description(JNIEnv* env, const holder_device_key_description& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceKeyDescription");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.key_fingerprint));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_device_key_owner(JNIEnv* env, const holder_device_key_owner& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceKeyOwner");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(JLjava/lang/Long;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].j = static_cast<jlong>(value.deploy_key_id);
  args[1].l = locals.add((value.account_id ? box_int64(env, *value.account_id) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.login));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.device_name));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_pull_clash(JNIEnv* env, const holder_pull_clash& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PullClash");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/PullClashKind;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/PullClashKept;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(to_java_holder_pull_clash_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.path));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.field));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_holder_pull_clash_kept(env, static_cast<int>(value.kept)));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.dropped_text));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_last_pull_changes(JNIEnv* env, const holder_last_pull_changes& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/LastPullChanges");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;ILjava/util/List;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(to_java_list(env, (value.merged_card_ids).items, (value.merged_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.kept_out_of_trash_card_ids).items, (value.kept_out_of_trash_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.restored_from_trash_card_ids).items, (value.restored_from_trash_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.conflict_copy_ids).items, (value.conflict_copy_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].i = static_cast<jint>(value.hidden_cards_repaired);
  args[5].l = locals.add(to_java_list(env, (value.clashes).items, (value.clashes).count, [&](const auto& item) -> jobject { return to_java_holder_pull_clash(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.pulled_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_conflict_copy(JNIEnv* env, const holder_conflict_copy& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopy");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/CardSummary;Lteam/holder/android/contract/CardSummary;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.original_card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add((value.original ? to_java_holder_card_summary(env, *value.original) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_card_summary(env, value.copy_card));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_sync_state(JNIEnv* env, const holder_sync_state& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SyncState");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/Long;Ljava/lang/Long;Ljava/lang/Long;IILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Long;ILjava/lang/Long;ILjava/lang/Long;Ljava/lang/Long;Lteam/holder/android/contract/LastPullChanges;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[17] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add((value.last_commit_at ? box_int64(env, *value.last_commit_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.last_push_at ? box_int64(env, *value.last_push_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add((value.last_pull_at ? box_int64(env, *value.last_pull_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[4].i = static_cast<jint>(value.uncommitted_changes_count);
  args[5].i = static_cast<jint>(value.unpushed_commits_count);
  args[6].l = locals.add(string(env, value.last_push_status));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(string(env, value.last_pull_status));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add(string(env, value.last_sync_error));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add((value.last_sync_error_at ? box_int64(env, *value.last_sync_error_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[10].i = static_cast<jint>(value.retry_count);
  args[11].l = locals.add((value.next_retry_at ? box_int64(env, *value.next_retry_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[12].i = static_cast<jint>(value.pull_retry_count);
  args[13].l = locals.add((value.next_pull_retry_at ? box_int64(env, *value.next_pull_retry_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[14].l = locals.add((value.updated_at ? box_int64(env, *value.updated_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[15].l = locals.add((value.last_pull_changes ? to_java_holder_last_pull_changes(env, *value.last_pull_changes) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[16].l = locals.add((value.conflict_copies ? to_java_list(env, value.conflict_copies->items, value.conflict_copies->count, [&](const auto& item) -> jobject { return to_java_holder_conflict_copy(env, item); }) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_conflict_changed_line(JNIEnv* env, const holder_conflict_changed_line& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictChangedLine");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(I)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].i = static_cast<jint>(value.line);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_conflict_comparison(JNIEnv* env, const holder_conflict_comparison& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictComparison");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Card;Lteam/holder/android/contract/Card;Ljava/util/List;Ljava/util/List;ZLteam/holder/android/contract/ConflictComparisonOriginalEditedOn;Lteam/holder/android/contract/ConflictComparisonCopyEditedOn;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(to_java_holder_card(env, value.original));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_card(env, value.copy_card));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.original_changed_lines).items, (value.original_changed_lines).count, [&](const auto& item) -> jobject { return to_java_holder_conflict_changed_line(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.copy_changed_lines).items, (value.copy_changed_lines).count, [&](const auto& item) -> jobject { return to_java_holder_conflict_changed_line(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].z = static_cast<jboolean>(value.truncated ? JNI_TRUE : JNI_FALSE);
  args[5].l = locals.add(to_java_holder_conflict_comparison_original_edited_on(env, static_cast<int>(value.original_edited_on)));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_holder_conflict_comparison_copy_edited_on(env, static_cast<int>(value.copy_edited_on)));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(string(env, value.review_token));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_conflict_copy_cleanup_review(JNIEnv* env, const holder_conflict_copy_cleanup_review& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopyCleanupReview");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Lteam/holder/android/contract/CardSummary;ZZLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[9] = {};
  args[0].l = locals.add(string(env, value.cleanup_token));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.copy_links).items, (value.copy_links).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.copy_milestones).items, (value.copy_milestones).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.backlinks).items, (value.backlinks).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.children).items, (value.children).count, [&](const auto& item) -> jobject { return to_java_holder_card_summary(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add((value.promotion_parent ? to_java_holder_card_summary(env, *value.promotion_parent) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[6].z = static_cast<jboolean>(value.placement_differs ? JNI_TRUE : JNI_FALSE);
  args[7].z = static_cast<jboolean>(value.preserves_original ? JNI_TRUE : JNI_FALSE);
  args[8].l = locals.add(to_java_list(env, (value.copy_tags).items, (value.copy_tags).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_conflict_resolution_result(JNIEnv* env, const holder_conflict_resolution_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictResolutionResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/Card;Lteam/holder/android/contract/ConflictCopyCleanupReview;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_card(env, value.card));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_conflict_copy_cleanup_review(env, value.cleanup));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_pull_changes(JNIEnv* env, const holder_pull_changes& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PullChanges");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;ILjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(to_java_list(env, (value.merged_card_ids).items, (value.merged_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.kept_out_of_trash_card_ids).items, (value.kept_out_of_trash_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.restored_from_trash_card_ids).items, (value.restored_from_trash_card_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.conflict_copy_ids).items, (value.conflict_copy_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].i = static_cast<jint>(value.hidden_cards_repaired);
  args[5].l = locals.add(to_java_list(env, (value.clashes).items, (value.clashes).count, [&](const auto& item) -> jobject { return to_java_holder_pull_clash(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_pull_phase(JNIEnv* env, const holder_pull_phase& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PullPhase");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ZLteam/holder/android/contract/PullPhaseStatus;IILteam/holder/android/contract/PullChanges;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].z = static_cast<jboolean>(value.attempted ? JNI_TRUE : JNI_FALSE);
  args[1].l = locals.add(to_java_holder_pull_phase_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].i = static_cast<jint>(value.conflicts_resolved);
  args[3].i = static_cast<jint>(value.hidden_cards_repaired);
  args[4].l = locals.add(to_java_holder_pull_changes(env, value.changes));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.error_message));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_push_phase(JNIEnv* env, const holder_push_phase& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/PushPhase");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ZLteam/holder/android/contract/PushPhaseStatus;IILjava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].z = static_cast<jboolean>(value.attempted ? JNI_TRUE : JNI_FALSE);
  args[1].l = locals.add(to_java_holder_push_phase_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].i = static_cast<jint>(value.ahead_count);
  args[3].i = static_cast<jint>(value.behind_count);
  args[4].l = locals.add(string(env, value.local_head_commit));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.error_message));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_sync_result(JNIEnv* env, const holder_sync_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SyncResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/SyncResultStatus;Ljava/lang/String;Lteam/holder/android/contract/PullPhase;Lteam/holder/android/contract/PushPhase;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_sync_result_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.remote_url));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_pull_phase(env, value.pull));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_holder_push_phase(env, value.push));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_due_sync_result(JNIEnv* env, const holder_due_sync_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/DueSyncResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/PullPhase;Lteam/holder/android/contract/PushPhase;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.remote_url));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_pull_phase(env, value.pull));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_push_phase(env, value.push));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_cleared_git_locks(JNIEnv* env, const holder_cleared_git_locks& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClearedGitLocks");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(to_java_list(env, (value.removed).items, (value.removed).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_server_key(JNIEnv* env, const holder_git_server_key& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitServerKey");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;ILjava/lang/String;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.host));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.port);
  args[2].l = locals.add(string(env, value.key));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.fingerprint));
  if (env->ExceptionCheck()) return nullptr;
  args[4].z = static_cast<jboolean>(value.trusted_elsewhere ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_remote_test_result(JNIEnv* env, const holder_remote_test_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/RemoteTestResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/RemoteTestResultStatus;Ljava/lang/String;ZLjava/lang/String;Lteam/holder/android/contract/GitServerKey;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_remote_test_result_status(env, static_cast<int>(value.status)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.remote_url));
  if (env->ExceptionCheck()) return nullptr;
  args[3].z = static_cast<jboolean>(value.remote_has_head ? JNI_TRUE : JNI_FALSE);
  args[4].l = locals.add(string(env, value.error_message));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add((value.server ? to_java_holder_git_server_key(env, *value.server) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_history_attribution(JNIEnv* env, const holder_history_attribution& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HistoryAttribution");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/HistoryAttributionState;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_holder_history_attribution_state(env, static_cast<int>(value.state)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.display_name));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_history_author(JNIEnv* env, const holder_history_author& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HistoryAuthor");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/HistoryAttribution;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.email));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.username));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add((value.attribution ? to_java_holder_history_attribution(env, *value.attribution) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_history_affected_path(JNIEnv* env, const holder_history_affected_path& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HistoryAffectedPath");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.path));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.detail));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_history_affected_object(JNIEnv* env, const holder_history_affected_object& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HistoryAffectedObject");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/HistoryAffectedObjectKind;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_holder_history_affected_object_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.paths).items, (value.paths).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_history_affected_path(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_activity(JNIEnv* env, const holder_project_activity& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectActivity");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Lteam/holder/android/contract/HistoryAuthor;JJLjava/lang/String;Ljava/util/List;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[8] = {};
  args[0].l = locals.add(string(env, value.oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.parent_oids).items, (value.parent_oids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_history_author(env, value.author));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.authored_at);
  args[4].j = static_cast<jlong>(value.committed_at);
  args[5].l = locals.add(string(env, value.message));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_list(env, (value.affected_objects).items, (value.affected_objects).count, [&](const auto& item) -> jobject { return to_java_holder_history_affected_object(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[7].z = static_cast<jboolean>(value.is_merge ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_project_history_page(JNIEnv* env, const holder_project_history_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectHistoryPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.head_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.activities).items, (value.activities).count, [&](const auto& item) -> jobject { return to_java_holder_project_activity(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  args[3].z = static_cast<jboolean>(value.scan_limited ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_save(JNIEnv* env, const holder_card_history_save& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistorySave");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;JJLjava/lang/String;Lteam/holder/android/contract/HistoryAttribution;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.parent_oids).items, (value.parent_oids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.authored_at);
  args[3].j = static_cast<jlong>(value.committed_at);
  args[4].l = locals.add(string(env, value.message));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add((value.attribution ? to_java_holder_history_attribution(env, *value.attribution) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_entry(JNIEnv* env, const holder_card_history_entry& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistoryEntry");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/util/List;Lteam/holder/android/contract/HistoryAuthor;JJLjava/lang/String;Ljava/lang/String;IZLjava/util/List;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[16] = {};
  args[0].l = locals.add(string(env, value.first_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.last_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.parent_oids).items, (value.parent_oids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.visible_parent_oids).items, (value.visible_parent_oids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_holder_history_author(env, value.author));
  if (env->ExceptionCheck()) return nullptr;
  args[5].j = static_cast<jlong>(value.started_at);
  args[6].j = static_cast<jlong>(value.ended_at);
  args[7].l = locals.add(string(env, value.kind));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add(string(env, value.summary));
  if (env->ExceptionCheck()) return nullptr;
  args[9].i = static_cast<jint>(value.commit_count);
  args[10].z = static_cast<jboolean>(value.is_merge ? JNI_TRUE : JNI_FALSE);
  args[11].l = locals.add(to_java_list(env, (value.saves).items, (value.saves).count, [&](const auto& item) -> jobject { return to_java_holder_card_history_save(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[12].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[13].l = locals.add(string(env, value.linked_resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[14].l = locals.add(string(env, value.resource_title));
  if (env->ExceptionCheck()) return nullptr;
  args[15].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_page(JNIEnv* env, const holder_card_history_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistoryPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.head_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.entries).items, (value.entries).count, [&](const auto& item) -> jobject { return to_java_holder_card_history_entry(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  args[3].z = static_cast<jboolean>(value.scan_limited ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_version(JNIEnv* env, const holder_card_history_version& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistoryVersion");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(ZLjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].z = static_cast<jboolean>(value.exists ? JNI_TRUE : JNI_FALSE);
  args[1].l = locals.add(string(env, value.oid));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.body));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_diff_line(JNIEnv* env, const holder_card_history_diff_line& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistoryDiffLine");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Long;Ljava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.origin));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.old_line ? box_int64(env, *value.old_line) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add((value.new_line ? box_int64(env, *value.new_line) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_comparison(JNIEnv* env, const holder_card_history_comparison& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistoryComparison");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/CardHistoryVersion;Lteam/holder/android/contract/CardHistoryVersion;Ljava/lang/String;Ljava/util/List;Ljava/util/List;Ljava/util/List;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(to_java_holder_card_history_version(env, value.before));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_card_history_version(env, value.after));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.summary));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.added_tags).items, (value.added_tags).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.removed_tags).items, (value.removed_tags).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.lines).items, (value.lines).count, [&](const auto& item) -> jobject { return to_java_holder_card_history_diff_line(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].z = static_cast<jboolean>(value.truncated ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_snapshot(JNIEnv* env, const holder_card_history_snapshot& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistorySnapshot");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/CardHistoryVersion;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_card_history_version(env, value.snapshot));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_history_restore_result(JNIEnv* env, const holder_card_history_restore_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardHistoryRestoreResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JLjava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.restored_from_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.result_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.updated_at);
  args[5].l = locals.add((value.deleted_at ? box_int64(env, *value.deleted_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource_history_revision(JNIEnv* env, const holder_resource_history_revision& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceHistoryRevision");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/HistoryAuthor;JLjava/lang/String;Ljava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_history_author(env, value.author));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.committed_at);
  args[3].l = locals.add(string(env, value.message));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add((value.authored_at ? box_int64(env, *value.authored_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource_history_page(JNIEnv* env, const holder_resource_history_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceHistoryPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.head_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.revisions).items, (value.revisions).count, [&](const auto& item) -> jobject { return to_java_holder_resource_history_revision(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  args[3].z = static_cast<jboolean>(value.scan_limited ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource_history_metadata(JNIEnv* env, const holder_resource_history_metadata& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceHistoryMetadata");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.type));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list_map(env, value.metadata));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource_history_snapshot(JNIEnv* env, const holder_resource_history_snapshot& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceHistorySnapshot");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ResourceHistoryMetadata;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.oid));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.snapshot ? to_java_holder_resource_history_metadata(env, *value.snapshot) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_resource_history_restore_result(JNIEnv* env, const holder_resource_history_restore_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceHistoryRestoreResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.restored_from_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.result_oid));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_my_identity(JNIEnv* env, const holder_my_identity& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MyIdentity");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].z = static_cast<jboolean>(value.available ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_my_commit_author(JNIEnv* env, const holder_my_commit_author& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/MyCommitAuthor");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/MyCommitAuthorMode;Lteam/holder/android/contract/MyCommitAuthorSource;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.revision));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_my_commit_author_mode(env, static_cast<int>(value.mode)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_my_commit_author_source(env, static_cast<int>(value.source)));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.email));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity(JNIEnv* env, const holder_identity& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Identity");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;JLjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.created_at);
  args[3].l = locals.add(string(env, value.preferred_name_claim_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_page(JNIEnv* env, const holder_identity_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Page");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_identity(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_name_match(JNIEnv* env, const holder_identity_name_match& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityNameMatch");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;ZZ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.claim_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].z = static_cast<jboolean>(value.preferred ? JNI_TRUE : JNI_FALSE);
  args[3].z = static_cast<jboolean>(value.spelling_variant ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_card_match(JNIEnv* env, const holder_identity_card_match& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityCardMatch");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;JZ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.excerpt));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.roles).items, (value.roles).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.role_count);
  args[5].z = static_cast<jboolean>(value.phrase_match ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_search_hit(JNIEnv* env, const holder_identity_search_hit& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentitySearchHit");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/IdentityNameMatch;Ljava/util/List;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.preferred_name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add((value.matched_name ? to_java_holder_identity_name_match(env, *value.matched_name) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.cards).items, (value.cards).count, [&](const auto& item) -> jobject { return to_java_holder_identity_card_match(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.matching_card_count);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_search_hit_page(JNIEnv* env, const holder_identity_search_hit_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Page");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_identity_search_hit(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_briefing_card(JNIEnv* env, const holder_briefing_card& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/BriefingCard");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.role));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_briefing_resource(JNIEnv* env, const holder_briefing_resource& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/BriefingResource");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.claim_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.role));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.updated_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_briefing(JNIEnv* env, const holder_identity_briefing& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityBriefing");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[14] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.viewer_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.recent_cards).items, (value.recent_cards).count, [&](const auto& item) -> jobject { return to_java_holder_briefing_card(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.recent_resources).items, (value.recent_resources).count, [&](const auto& item) -> jobject { return to_java_holder_briefing_resource(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.recorded_days).items, (value.recorded_days).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_list(env, (value.recorded_instants).items, (value.recorded_instants).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(to_java_list(env, (value.unconfirmed_days).items, (value.unconfirmed_days).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add(to_java_list(env, (value.unconfirmed_instants).items, (value.unconfirmed_instants).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(to_java_list(env, (value.upcoming_days).items, (value.upcoming_days).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[10].l = locals.add(to_java_list(env, (value.upcoming_instants).items, (value.upcoming_instants).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[11].l = locals.add(to_java_list(env, (value.responsible).items, (value.responsible).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[12].l = locals.add(to_java_list(env, (value.promised_to).items, (value.promised_to).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[13].l = locals.add(to_java_list(env, (value.more).items, (value.more).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_reference(JNIEnv* env, const holder_claim_reference& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimReference");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/ClaimReferenceObjectType;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_claim_reference_object_type(env, static_cast<int>(value.object_type)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.object_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_text(JNIEnv* env, const holder_claim_text& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimText");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/ClaimTextKind;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_claim_text_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_account(JNIEnv* env, const holder_claim_account& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimAccount");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/ClaimAccountKind;Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ClaimAccountIdentifierType;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(to_java_holder_claim_account_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.service));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.host));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_holder_claim_account_identifier_type(env, static_cast<int>(value.identifier_type)));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.identifier));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_relationship(JNIEnv* env, const holder_claim_relationship& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimRelationship");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/ClaimRelationshipKind;Lteam/holder/android/contract/ClaimReference;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_claim_relationship_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_claim_reference(env, value.target));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_from(JNIEnv* env, const holder_claim_from& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimFrom");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/ClaimFromKind;JLjava/lang/Long;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_holder_claim_from_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].j = static_cast<jlong>(value.valid_from);
  args[2].l = locals.add((value.duration_seconds ? box_int64(env, *value.duration_seconds) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_until(JNIEnv* env, const holder_claim_until& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimUntil");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/ClaimUntilKind;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_holder_claim_until_kind(env, static_cast<int>(value.kind)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].j = static_cast<jlong>(value.valid_until);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim(JNIEnv* env, const holder_claim& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Claim");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/ClaimReference;Ljava/lang/String;Lteam/holder/android/contract/ClaimValue;Lteam/holder/android/contract/ClaimValidity;JLjava/lang/String;Lteam/holder/android/contract/ClaimReference;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[11] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.claim_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_claim_reference(env, value.subject));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.property));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_holder_claim_value(env, value.value));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add((value.validity ? to_java_holder_claim_validity(env, *value.validity) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[6].j = static_cast<jlong>(value.recorded_at);
  args[7].l = locals.add(string(env, value.asserted_by));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add((value.source ? to_java_holder_claim_reference(env, *value.source) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(string(env, value.corrects));
  if (env->ExceptionCheck()) return nullptr;
  args[10].z = static_cast<jboolean>(value.withdrawn ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_claim_page(JNIEnv* env, const holder_claim_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Page");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_claim(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_author_observation(JNIEnv* env, const holder_git_author_observation& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorObservation");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.email));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.authored_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_author_observation_page(JNIEnv* env, const holder_git_author_observation_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/Page");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_git_author_observation(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_contributor_author(JNIEnv* env, const holder_git_contributor_author& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitContributorAuthor");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;JLjava/lang/String;J)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.email));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.commit_count);
  args[3].l = locals.add(string(env, value.example_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[4].j = static_cast<jlong>(value.example_authored_at);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_contributor(JNIEnv* env, const holder_git_contributor& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitContributor");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/GitContributorState;Ljava/lang/String;Ljava/lang/String;JJJLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(to_java_holder_git_contributor_state(env, static_cast<int>(value.state)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.display_name));
  if (env->ExceptionCheck()) return nullptr;
  args[3].j = static_cast<jlong>(value.commit_count);
  args[4].j = static_cast<jlong>(value.first_authored_at);
  args[5].j = static_cast<jlong>(value.last_authored_at);
  args[6].l = locals.add(to_java_list(env, (value.authors).items, (value.authors).count, [&](const auto& item) -> jobject { return to_java_holder_git_contributor_author(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_contributor_page(JNIEnv* env, const holder_git_contributor_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitContributorPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/util/List;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.head_oid));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_list(env, (value.items).items, (value.items).count, [&](const auto& item) -> jobject { return to_java_holder_git_contributor(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.next_cursor));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_author_review_result(JNIEnv* env, const holder_git_author_review_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorReviewResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(to_java_list(env, (value.changes).items, (value.changes).count, [&](const auto& item) -> jobject { return to_java_holder_claim(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_git_author_resolution(JNIEnv* env, const holder_git_author_resolution& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorResolution");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/GitAuthorResolutionState;Ljava/lang/String;Lteam/holder/android/contract/GitAuthorResolutionReason;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(to_java_holder_git_author_resolution_state(env, static_cast<int>(value.state)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_git_author_resolution_reason(env, static_cast<int>(value.reason)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.claim_ids).items, (value.claim_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_match(JNIEnv* env, const holder_identity_match& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityMatch");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Lteam/holder/android/contract/IdentityMatchState;Ljava/util/List;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.first_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.second_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_holder_identity_match_state(env, static_cast<int>(value.state)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.proposal_ids).items, (value.proposal_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.confirmation_ids).items, (value.confirmation_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.decline_ids).items, (value.decline_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_identity_group(JNIEnv* env, const holder_identity_group& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityGroup");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.identity_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(to_java_list(env, (value.identity_ids).items, (value.identity_ids).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(to_java_list(env, (value.matches).items, (value.matches).count, [&](const auto& item) -> jobject { return to_java_holder_identity_match(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_trash_item(JNIEnv* env, const holder_trash_item& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TrashItem");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/TrashItemType;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JLjava/lang/Long;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[10] = {};
  args[0].l = locals.add(to_java_holder_trash_item_type(env, static_cast<int>(value.type)));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.message_id));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.thread_id));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.role));
  if (env->ExceptionCheck()) return nullptr;
  args[7].j = static_cast<jlong>(value.deleted_at);
  args[8].l = locals.add((value.created_at ? box_int64(env, *value.created_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(string(env, value.rel_path));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_trash_empty_result(JNIEnv* env, const holder_trash_empty_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TrashEmptyResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[1] = {};
  args[0].l = locals.add(string(env, value.project_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_trash_delete_result(JNIEnv* env, const holder_trash_delete_result& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TrashDeleteResult");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.message_id));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_search_card(JNIEnv* env, const holder_search_card& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SearchCard");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;JJLjava/lang/String;DLjava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.card_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.title));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.updated_at);
  args[3].j = static_cast<jlong>(value.created_at);
  args[4].l = locals.add(string(env, value.snippet));
  if (env->ExceptionCheck()) return nullptr;
  args[5].d = static_cast<jdouble>(value.rank);
  args[6].l = locals.add(string(env, value.card_type));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_search_message(JNIEnv* env, const holder_search_message& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SearchMessage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;JLjava/lang/String;D)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.message_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].j = static_cast<jlong>(value.created_at);
  args[2].l = locals.add(string(env, value.snippet));
  if (env->ExceptionCheck()) return nullptr;
  args[3].d = static_cast<jdouble>(value.rank);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_search_resource(JNIEnv* env, const holder_search_resource& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SearchResource");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;D)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[4] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.snippet));
  if (env->ExceptionCheck()) return nullptr;
  args[3].d = static_cast<jdouble>(value.rank);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_search_pdf_page(JNIEnv* env, const holder_search_pdf_page& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SearchPdfPage");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;I)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.asset_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.filename));
  if (env->ExceptionCheck()) return nullptr;
  args[2].i = static_cast<jint>(value.page_number);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_search_text_range(JNIEnv* env, const holder_search_text_range& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SearchTextRange");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(II)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[2] = {};
  args[0].i = static_cast<jint>(value.start_byte);
  args[1].i = static_cast<jint>(value.end_byte);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_search_pdf_match(JNIEnv* env, const holder_search_pdf_match& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SearchPdfMatch");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DLteam/holder/android/contract/SearchPdfPage;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[11] = {};
  args[0].l = locals.add(string(env, value.resource_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.label));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.snippet));
  if (env->ExceptionCheck()) return nullptr;
  args[3].d = static_cast<jdouble>(value.rank);
  args[4].l = locals.add(to_java_holder_search_pdf_page(env, value.pdf_page));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(string(env, value.extraction_id));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(string(env, value.page_text_sha256));
  if (env->ExceptionCheck()) return nullptr;
  args[7].l = locals.add(string(env, value.translation_id));
  if (env->ExceptionCheck()) return nullptr;
  args[8].l = locals.add(string(env, value.attachment_sha256));
  if (env->ExceptionCheck()) return nullptr;
  args[9].l = locals.add(to_java_list(env, (value.snippet_ranges).items, (value.snippet_ranges).count, [&](const auto& item) -> jobject { return to_java_holder_search_text_range(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[10].l = locals.add(to_java_list(env, (value.page_match_ranges).items, (value.page_match_ranges).count, [&](const auto& item) -> jobject { return to_java_holder_search_text_range(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_term_statistic(JNIEnv* env, const holder_term_statistic& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TermStatistic");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;JJ)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.term));
  if (env->ExceptionCheck()) return nullptr;
  args[1].j = static_cast<jlong>(value.cards);
  args[2].j = static_cast<jlong>(value.occurrences);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_term_statistics(JNIEnv* env, const holder_term_statistics& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/TermStatistics");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;JJJJZLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[11] = {};
  args[0].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.segmenter));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.stemmer));
  if (env->ExceptionCheck()) return nullptr;
  args[3].i = static_cast<jint>(value.version);
  args[4].l = locals.add(string(env, value.unicode_version));
  if (env->ExceptionCheck()) return nullptr;
  args[5].j = static_cast<jlong>(value.live_cards);
  args[6].j = static_cast<jlong>(value.counted_cards);
  args[7].j = static_cast<jlong>(value.distinct_terms);
  args[8].j = static_cast<jlong>(value.occurrences);
  args[9].z = static_cast<jboolean>(value.complete ? JNI_TRUE : JNI_FALSE);
  args[10].l = locals.add(to_java_list(env, (value.terms).items, (value.terms).count, [&](const auto& item) -> jobject { return to_java_holder_term_statistic(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_keyphrase(JNIEnv* env, const holder_card_keyphrase& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardKeyphrase");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;DLjava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.text));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.key));
  if (env->ExceptionCheck()) return nullptr;
  args[2].d = static_cast<jdouble>(value.score);
  args[3].l = locals.add(to_java_list(env, (value.title).items, (value.title).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(to_java_list(env, (value.body).items, (value.body).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_keyphrases(JNIEnv* env, const holder_card_keyphrases& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardKeyphrases");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IILjava/lang/String;JJZLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[11] = {};
  args[0].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.stemmer));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.stopwords));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.segmenter));
  if (env->ExceptionCheck()) return nullptr;
  args[4].i = static_cast<jint>(value.version);
  args[5].i = static_cast<jint>(value.text_version);
  args[6].l = locals.add(string(env, value.unicode_version));
  if (env->ExceptionCheck()) return nullptr;
  args[7].j = static_cast<jlong>(value.live_cards);
  args[8].j = static_cast<jlong>(value.counted_cards);
  args[9].z = static_cast<jboolean>(value.complete ? JNI_TRUE : JNI_FALSE);
  args[10].l = locals.add(to_java_list(env, (value.keyphrases).items, (value.keyphrases).count, [&](const auto& item) -> jobject { return to_java_holder_card_keyphrase(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_similar_card(JNIEnv* env, const holder_similar_card& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SimilarCard");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/CardSummary;DLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(to_java_holder_card_summary(env, value.card));
  if (env->ExceptionCheck()) return nullptr;
  args[1].d = static_cast<jdouble>(value.score);
  args[2].l = locals.add(to_java_list(env, (value.shared).items, (value.shared).count, [&](const auto& item) -> jobject { return string(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_similar_cards(JNIEnv* env, const holder_similar_cards& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SimilarCards");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;IJJZLjava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.version);
  args[2].j = static_cast<jlong>(value.live_cards);
  args[3].j = static_cast<jlong>(value.counted_cards);
  args[4].z = static_cast<jboolean>(value.complete ? JNI_TRUE : JNI_FALSE);
  args[5].l = locals.add(to_java_list(env, (value.cards).items, (value.cards).count, [&](const auto& item) -> jobject { return to_java_holder_similar_card(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_suggested_tag(JNIEnv* env, const holder_suggested_tag& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SuggestedTag");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Lteam/holder/android/contract/SuggestedTagFoundBy;ZDLjava/util/List;Ljava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.tag));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(to_java_holder_suggested_tag_found_by(env, static_cast<int>(value.found_by)));
  if (env->ExceptionCheck()) return nullptr;
  args[2].z = static_cast<jboolean>(value.exact ? JNI_TRUE : JNI_FALSE);
  args[3].d = static_cast<jdouble>(value.score);
  args[4].l = locals.add(to_java_list(env, (value.title).items, (value.title).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[5].l = locals.add(to_java_list(env, (value.body).items, (value.body).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_list(env, (value.similar_cards).items, (value.similar_cards).count, [&](const auto& item) -> jobject { return to_java_holder_card_summary(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_suggested_link(JNIEnv* env, const holder_suggested_link& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/SuggestedLink");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Lteam/holder/android/contract/CardSummary;ZLteam/holder/android/contract/SuggestedLinkFoundBy;ZDLjava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(to_java_holder_card_summary(env, value.card));
  if (env->ExceptionCheck()) return nullptr;
  args[1].z = static_cast<jboolean>(value.ambiguous ? JNI_TRUE : JNI_FALSE);
  args[2].l = locals.add(to_java_holder_suggested_link_found_by(env, static_cast<int>(value.found_by)));
  if (env->ExceptionCheck()) return nullptr;
  args[3].z = static_cast<jboolean>(value.exact ? JNI_TRUE : JNI_FALSE);
  args[4].d = static_cast<jdouble>(value.score);
  args[5].l = locals.add(to_java_list(env, (value.title).items, (value.title).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_list(env, (value.body).items, (value.body).count, [&](const auto& item) -> jobject { return to_java_holder_span(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_card_connections(JNIEnv* env, const holder_card_connections& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardConnections");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;IJJZLjava/util/List;Ljava/util/List;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[7] = {};
  args[0].l = locals.add(string(env, value.language));
  if (env->ExceptionCheck()) return nullptr;
  args[1].i = static_cast<jint>(value.version);
  args[2].j = static_cast<jlong>(value.live_cards);
  args[3].j = static_cast<jlong>(value.counted_cards);
  args[4].z = static_cast<jboolean>(value.complete ? JNI_TRUE : JNI_FALSE);
  args[5].l = locals.add(to_java_list(env, (value.tags).items, (value.tags).count, [&](const auto& item) -> jobject { return to_java_holder_suggested_tag(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  args[6].l = locals.add(to_java_list(env, (value.links).items, (value.links).count, [&](const auto& item) -> jobject { return to_java_holder_suggested_link(env, item); }));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_home_device(JNIEnv* env, const holder_home_device& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HomeDevice");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;JLjava/lang/Long;Ljava/lang/String;Z)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[6] = {};
  args[0].l = locals.add(string(env, value.device_id));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.name));
  if (env->ExceptionCheck()) return nullptr;
  args[2].j = static_cast<jlong>(value.added_at);
  args[3].l = locals.add((value.joined_at ? box_int64(env, *value.joined_at) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.ssh_key));
  if (env->ExceptionCheck()) return nullptr;
  args[5].z = static_cast<jboolean>(value.this_device ? JNI_TRUE : JNI_FALSE);
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_home_to_join(JNIEnv* env, const holder_home_to_join& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HomeToJoin");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[5] = {};
  args[0].l = locals.add(string(env, value.address));
  if (env->ExceptionCheck()) return nullptr;
  args[1].l = locals.add(string(env, value.server));
  if (env->ExceptionCheck()) return nullptr;
  args[2].l = locals.add(string(env, value.account));
  if (env->ExceptionCheck()) return nullptr;
  args[3].l = locals.add(string(env, value.computer));
  if (env->ExceptionCheck()) return nullptr;
  args[4].l = locals.add(string(env, value.home_code));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

jobject to_java_holder_home_join_progress(JNIEnv* env, const holder_home_join_progress& value) {
  static const jclass type = global_class(env, "team/holder/android/contract/HomeJoinProgress");
  if (!type) return nullptr;
  static const jmethodID constructor = env->GetMethodID(type, "<init>", "(Ljava/lang/String;ZLteam/holder/android/contract/Project;)V");
  if (!constructor) return nullptr;
  Locals locals(env);
  jvalue args[3] = {};
  args[0].l = locals.add(string(env, value.number));
  if (env->ExceptionCheck()) return nullptr;
  args[1].z = static_cast<jboolean>(value.needs_confirming ? JNI_TRUE : JNI_FALSE);
  args[2].l = locals.add((value.project ? to_java_holder_project(env, *value.project) : nullptr));
  if (env->ExceptionCheck()) return nullptr;
  return env->NewObjectA(type, constructor, args);
}

bool from_java_holder_span(JNIEnv* env, jobject object, holder_span& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Span");
  if (!type) return false;
  static const jfieldID field_start = env->GetFieldID(type, "start", "I");
  static const jfieldID field_end = env->GetFieldID(type, "end", "I");
  out = holder_span{};
  out.start = static_cast<decltype(out.start)>(env->GetIntField(object, field_start));
  out.end = static_cast<decltype(out.end)>(env->GetIntField(object, field_end));
  return !env->ExceptionCheck();
}

bool from_java_holder_segmentation(JNIEnv* env, jobject object, holder_segmentation& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Segmentation");
  if (!type) return false;
  static const jfieldID field_segmenter = env->GetFieldID(type, "segmenter", "Ljava/lang/String;");
  static const jfieldID field_tokens = env->GetFieldID(type, "tokens", "Ljava/util/List;");
  static const jfieldID field_sentences = env->GetFieldID(type, "sentences", "Ljava/util/List;");
  out = holder_segmentation{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_segmenter));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.segmenter)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_tokens));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.tokens.items, out.tokens.count,
                        [&](jobject item, auto& element) { return from_java_holder_span(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_sentences));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.sentences.items, out.sentences.count,
                        [&](jobject item, auto& element) { return from_java_holder_span(env, item, element, keep); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_milestone_date(JNIEnv* env, jobject object, holder_milestone_date& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestoneDate");
  if (!type) return false;
  static const jfieldID field_role = env->GetFieldID(type, "role", "Ljava/lang/String;");
  static const jfieldID field_date = env->GetFieldID(type, "date", "Ljava/lang/String;");
  static const jfieldID field_datetime = env->GetFieldID(type, "datetime", "Ljava/lang/String;");
  out = holder_milestone_date{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_role));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.role)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_date));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.date)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_datetime));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.datetime)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_milestone_person(JNIEnv* env, jobject object, holder_milestone_person& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestonePerson");
  if (!type) return false;
  static const jfieldID field_identity_id = env->GetFieldID(type, "identityId", "Ljava/lang/String;");
  static const jfieldID field_role = env->GetFieldID(type, "role", "Lteam/holder/android/contract/MilestonePersonRole;");
  out = holder_milestone_person{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identity_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.identity_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_role));
    if (env->ExceptionCheck()) return false;
    out.role = item ? static_cast<holder_milestone_person_role>(ordinal(env, item) + 1) : static_cast<holder_milestone_person_role>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_milestone_resolution(JNIEnv* env, jobject object, holder_milestone_resolution& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestoneResolution");
  if (!type) return false;
  static const jfieldID field_outcome = env->GetFieldID(type, "outcome", "Lteam/holder/android/contract/MilestoneResolutionOutcome;");
  out = holder_milestone_resolution{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_outcome));
    if (env->ExceptionCheck()) return false;
    out.outcome = item ? static_cast<holder_milestone_resolution_outcome>(ordinal(env, item) + 1) : static_cast<holder_milestone_resolution_outcome>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_document_revision(JNIEnv* env, jobject object, holder_document_revision& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DocumentRevision");
  if (!type) return false;
  static const jfieldID field_resource_id = env->GetFieldID(type, "resourceId", "Ljava/lang/String;");
  static const jfieldID field_revision_oid = env->GetFieldID(type, "revisionOid", "Ljava/lang/String;");
  out = holder_document_revision{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_resource_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.resource_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_revision_oid));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.revision_oid)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_translation_page(JNIEnv* env, jobject object, holder_translation_page& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/TranslationPage");
  if (!type) return false;
  static const jfieldID field_source_page_number = env->GetFieldID(type, "sourcePageNumber", "I");
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  static const jfieldID field_language_unclassified = env->GetFieldID(type, "languageUnclassified", "Ljava/lang/Boolean;");
  out = holder_translation_page{};
  out.source_page_number = static_cast<decltype(out.source_page_number)>(env->GetIntField(object, field_source_page_number));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language_unclassified));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.language_unclassified)>>>>();
      *held = unbox_bool(env, item);
      out.language_unclassified = held;
    } else {
      out.language_unclassified = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_translation_provenance(JNIEnv* env, jobject object, holder_translation_provenance& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/TranslationProvenance");
  if (!type) return false;
  static const jfieldID field_processor = env->GetFieldID(type, "processor", "Ljava/lang/String;");
  static const jfieldID field_processor_version = env->GetFieldID(type, "processorVersion", "Ljava/lang/String;");
  static const jfieldID field_model = env->GetFieldID(type, "model", "Ljava/lang/String;");
  static const jfieldID field_instructions = env->GetFieldID(type, "instructions", "Ljava/lang/String;");
  static const jfieldID field_source_language = env->GetFieldID(type, "sourceLanguage", "Ljava/lang/String;");
  out = holder_translation_provenance{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_processor));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.processor)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_processor_version));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.processor_version)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_model));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.model)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_instructions));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.instructions)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.source_language)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_ocr_page(JNIEnv* env, jobject object, holder_ocr_page& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/OcrPage");
  if (!type) return false;
  static const jfieldID field_page_number = env->GetFieldID(type, "pageNumber", "I");
  out = holder_ocr_page{};
  out.page_number = static_cast<decltype(out.page_number)>(env->GetIntField(object, field_page_number));
  return !env->ExceptionCheck();
}

bool from_java_holder_extraction_page(JNIEnv* env, jobject object, holder_extraction_page& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionPage");
  if (!type) return false;
  static const jfieldID field_page_number = env->GetFieldID(type, "pageNumber", "I");
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  out = holder_extraction_page{};
  out.page_number = static_cast<decltype(out.page_number)>(env->GetIntField(object, field_page_number));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_extraction_source(JNIEnv* env, jobject object, holder_extraction_source& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionSource");
  if (!type) return false;
  static const jfieldID field_resource_id = env->GetFieldID(type, "resourceId", "Ljava/lang/String;");
  static const jfieldID field_asset_id = env->GetFieldID(type, "assetId", "Ljava/lang/String;");
  static const jfieldID field_plaintext_sha256 = env->GetFieldID(type, "plaintextSha256", "Ljava/lang/String;");
  out = holder_extraction_source{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_resource_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.resource_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asset_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asset_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_plaintext_sha256));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.plaintext_sha256)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_extraction_provenance(JNIEnv* env, jobject object, holder_extraction_provenance& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ExtractionProvenance");
  if (!type) return false;
  static const jfieldID field_operation = env->GetFieldID(type, "operation", "Ljava/lang/String;");
  static const jfieldID field_processor = env->GetFieldID(type, "processor", "Ljava/lang/String;");
  static const jfieldID field_processor_version = env->GetFieldID(type, "processorVersion", "Ljava/lang/String;");
  static const jfieldID field_text_layout = env->GetFieldID(type, "textLayout", "Ljava/lang/String;");
  out = holder_extraction_provenance{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_operation));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.operation)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_processor));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.processor)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_processor_version));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.processor_version)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text_layout));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text_layout)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_ocr_provenance(JNIEnv* env, jobject object, holder_ocr_provenance& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/OcrProvenance");
  if (!type) return false;
  static const jfieldID field_processor_version = env->GetFieldID(type, "processorVersion", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_pages = env->GetFieldID(type, "pages", "Ljava/util/List;");
  out = holder_ocr_provenance{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_processor_version));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.processor_version)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_pages));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.pages.items, out.pages.count,
                        [&](jobject item, auto& element) { return from_java_holder_ocr_page(env, item, element, keep); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_project_device(JNIEnv* env, jobject object, holder_project_device& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectDevice");
  if (!type) return false;
  static const jfieldID field_deploy_key_id = env->GetFieldID(type, "deployKeyId", "J");
  static const jfieldID field_key_fingerprint = env->GetFieldID(type, "keyFingerprint", "Ljava/lang/String;");
  static const jfieldID field_repository = env->GetFieldID(type, "repository", "Ljava/lang/String;");
  static const jfieldID field_device_name = env->GetFieldID(type, "deviceName", "Ljava/lang/String;");
  static const jfieldID field_host_user_id = env->GetFieldID(type, "hostUserId", "Ljava/lang/Long;");
  static const jfieldID field_host_login = env->GetFieldID(type, "hostLogin", "Ljava/lang/String;");
  static const jfieldID field_request_number = env->GetFieldID(type, "requestNumber", "Ljava/lang/Integer;");
  static const jfieldID field_added_at = env->GetFieldID(type, "addedAt", "J");
  static const jfieldID field_added_by = env->GetFieldID(type, "addedBy", "Ljava/lang/String;");
  out = holder_project_device{};
  out.deploy_key_id = static_cast<decltype(out.deploy_key_id)>(env->GetLongField(object, field_deploy_key_id));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_key_fingerprint));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.key_fingerprint)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_repository));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.repository)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_device_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.device_name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_host_user_id));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.host_user_id)>>>>();
      *held = unbox_int64(env, item);
      out.host_user_id = held;
    } else {
      out.host_user_id = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_host_login));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.host_login)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_request_number));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.request_number)>>>>();
      *held = unbox_int32(env, item);
      out.request_number = held;
    } else {
      out.request_number = nullptr;
    }
  }
  out.added_at = static_cast<decltype(out.added_at)>(env->GetLongField(object, field_added_at));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_added_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.added_by)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_device_request(JNIEnv* env, jobject object, holder_device_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequest");
  if (!type) return false;
  static const jfieldID field_public_key = env->GetFieldID(type, "publicKey", "Ljava/lang/String;");
  static const jfieldID field_device_name = env->GetFieldID(type, "deviceName", "Ljava/lang/String;");
  static const jfieldID field_repository = env->GetFieldID(type, "repository", "Ljava/lang/String;");
  out = holder_device_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_public_key));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.public_key)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_device_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.device_name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_repository));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.repository)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_claim_reference(JNIEnv* env, jobject object, holder_claim_reference& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimReference");
  if (!type) return false;
  static const jfieldID field_object_type = env->GetFieldID(type, "objectType", "Lteam/holder/android/contract/ClaimReferenceObjectType;");
  static const jfieldID field_object_id = env->GetFieldID(type, "objectId", "Ljava/lang/String;");
  out = holder_claim_reference{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_object_type));
    if (env->ExceptionCheck()) return false;
    out.object_type = item ? static_cast<holder_claim_reference_object_type>(ordinal(env, item) + 1) : static_cast<holder_claim_reference_object_type>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_object_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.object_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_claim_text(JNIEnv* env, jobject object, holder_claim_text& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimText");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/ClaimTextKind;");
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  out = holder_claim_text{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_claim_text_kind>(ordinal(env, item) + 1) : static_cast<holder_claim_text_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_claim_account(JNIEnv* env, jobject object, holder_claim_account& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimAccount");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/ClaimAccountKind;");
  static const jfieldID field_service = env->GetFieldID(type, "service", "Ljava/lang/String;");
  static const jfieldID field_host = env->GetFieldID(type, "host", "Ljava/lang/String;");
  static const jfieldID field_identifier_type = env->GetFieldID(type, "identifierType", "Lteam/holder/android/contract/ClaimAccountIdentifierType;");
  static const jfieldID field_identifier = env->GetFieldID(type, "identifier", "Ljava/lang/String;");
  out = holder_claim_account{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_claim_account_kind>(ordinal(env, item) + 1) : static_cast<holder_claim_account_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_service));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.service)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_host));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.host)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identifier_type));
    if (env->ExceptionCheck()) return false;
    out.identifier_type = item ? static_cast<holder_claim_account_identifier_type>(ordinal(env, item) + 1) : static_cast<holder_claim_account_identifier_type>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identifier));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.identifier)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_claim_relationship(JNIEnv* env, jobject object, holder_claim_relationship& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimRelationship");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/ClaimRelationshipKind;");
  static const jfieldID field_target = env->GetFieldID(type, "target", "Lteam/holder/android/contract/ClaimReference;");
  out = holder_claim_relationship{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_claim_relationship_kind>(ordinal(env, item) + 1) : static_cast<holder_claim_relationship_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_claim_reference(env, item, out.target, keep)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_claim_from(JNIEnv* env, jobject object, holder_claim_from& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimFrom");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/ClaimFromKind;");
  static const jfieldID field_valid_from = env->GetFieldID(type, "validFrom", "J");
  static const jfieldID field_duration_seconds = env->GetFieldID(type, "durationSeconds", "Ljava/lang/Long;");
  out = holder_claim_from{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_claim_from_kind>(ordinal(env, item) + 1) : static_cast<holder_claim_from_kind>(0);
  }
  out.valid_from = static_cast<decltype(out.valid_from)>(env->GetLongField(object, field_valid_from));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_duration_seconds));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.duration_seconds)>>>>();
      *held = unbox_int64(env, item);
      out.duration_seconds = held;
    } else {
      out.duration_seconds = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_claim_until(JNIEnv* env, jobject object, holder_claim_until& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ClaimUntil");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/ClaimUntilKind;");
  static const jfieldID field_valid_until = env->GetFieldID(type, "validUntil", "J");
  out = holder_claim_until{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_claim_until_kind>(ordinal(env, item) + 1) : static_cast<holder_claim_until_kind>(0);
  }
  out.valid_until = static_cast<decltype(out.valid_until)>(env->GetLongField(object, field_valid_until));
  return !env->ExceptionCheck();
}

bool from_java_holder_language_sample(JNIEnv* env, jobject object, holder_language_sample& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/LanguageSample");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/LanguageSampleKind;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Ljava/lang/String;");
  out = holder_language_sample{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_language_sample_kind>(ordinal(env, item) + 1) : static_cast<holder_language_sample_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_value));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.value)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_source_language(JNIEnv* env, jobject object, holder_source_language& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/SourceLanguage");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/SourceLanguageKind;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Ljava/lang/String;");
  out = holder_source_language{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_source_language_kind>(ordinal(env, item) + 1) : static_cast<holder_source_language_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_value));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.value)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_ocr_configuration(JNIEnv* env, jobject object, holder_ocr_configuration& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/OcrConfiguration");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/OcrConfigurationKind;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Ljava/lang/String;");
  out = holder_ocr_configuration{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_ocr_configuration_kind>(ordinal(env, item) + 1) : static_cast<holder_ocr_configuration_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_value));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.value)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_usable_title(JNIEnv* env, jobject object, holder_usable_title& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/UsableTitle");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/UsableTitleKind;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Ljava/lang/String;");
  out = holder_usable_title{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_usable_title_kind>(ordinal(env, item) + 1) : static_cast<holder_usable_title_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_value));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.value)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_source_text_available(JNIEnv* env, jobject object, holder_source_text_available& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/SourceTextAvailable");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/SourceTextAvailableKind;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Z");
  out = holder_source_text_available{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_source_text_available_kind>(ordinal(env, item) + 1) : static_cast<holder_source_text_available_kind>(0);
  }
  out.value = env->GetBooleanField(object, field_value) == JNI_TRUE;
  return !env->ExceptionCheck();
}

bool from_java_holder_ready_model(JNIEnv* env, jobject object, holder_ready_model& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ReadyModel");
  if (!type) return false;
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/ReadyModelKind;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Ljava/lang/String;");
  out = holder_ready_model{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    out.kind = item ? static_cast<holder_ready_model_kind>(ordinal(env, item) + 1) : static_cast<holder_ready_model_kind>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_value));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.value)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_state(JNIEnv* env, jobject object, holder_state& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/State");
  if (!type) return false;
  static const jfieldID field_facts = env->GetFieldID(type, "facts", "Ljava/util/List;");
  out = holder_state{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_facts));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.facts.items, out.facts.count,
                        [&](jobject item, auto& element) { return from_java_holder_fact(env, item, element, keep); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_known(JNIEnv* env, jobject object, holder_known& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Known");
  if (!type) return false;
  static const jfieldID field_fact_kind = env->GetFieldID(type, "factKind", "Lteam/holder/android/contract/KnownFactKind;");
  out = holder_known{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_fact_kind));
    if (env->ExceptionCheck()) return false;
    out.fact_kind = item ? static_cast<holder_known_fact_kind>(ordinal(env, item) + 1) : static_cast<holder_known_fact_kind>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_condition(JNIEnv* env, jobject object, holder_condition& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Condition");
  if (!type) return false;
  static const jfieldID field_exact = env->GetFieldID(type, "exact", "Lteam/holder/android/contract/Fact;");
  static const jfieldID field_known = env->GetFieldID(type, "known", "Lteam/holder/android/contract/Known;");
  out = holder_condition{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_exact));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_fact>();
      if (!from_java_holder_fact(env, item, *held, keep)) return false;
      out.exact = held;
    } else {
      out.exact = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_known));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_known>();
      if (!from_java_holder_known(env, item, *held, keep)) return false;
      out.known = held;
    } else {
      out.known = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_goal(JNIEnv* env, jobject object, holder_goal& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Goal");
  if (!type) return false;
  static const jfieldID field_conditions = env->GetFieldID(type, "conditions", "Ljava/util/List;");
  out = holder_goal{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_conditions));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.conditions.items, out.conditions.count,
                        [&](jobject item, auto& element) { return from_java_holder_condition(env, item, element, keep); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_observe(JNIEnv* env, jobject object, holder_observe& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Observe");
  if (!type) return false;
  static const jfieldID field_fact_kind = env->GetFieldID(type, "factKind", "Lteam/holder/android/contract/ObserveFactKind;");
  out = holder_observe{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_fact_kind));
    if (env->ExceptionCheck()) return false;
    out.fact_kind = item ? static_cast<holder_observe_fact_kind>(ordinal(env, item) + 1) : static_cast<holder_observe_fact_kind>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_effect(JNIEnv* env, jobject object, holder_effect& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Effect");
  if (!type) return false;
  static const jfieldID field_assign = env->GetFieldID(type, "assign", "Lteam/holder/android/contract/Fact;");
  static const jfieldID field_observe = env->GetFieldID(type, "observe", "Lteam/holder/android/contract/Observe;");
  out = holder_effect{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_assign));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_fact>();
      if (!from_java_holder_fact(env, item, *held, keep)) return false;
      out.assign = held;
    } else {
      out.assign = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_observe));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_observe>();
      if (!from_java_holder_observe(env, item, *held, keep)) return false;
      out.observe = held;
    } else {
      out.observe = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_action(JNIEnv* env, jobject object, holder_action& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/Action");
  if (!type) return false;
  static const jfieldID field_action_id = env->GetFieldID(type, "actionId", "Ljava/lang/String;");
  static const jfieldID field_preconditions = env->GetFieldID(type, "preconditions", "Ljava/util/List;");
  static const jfieldID field_effects = env->GetFieldID(type, "effects", "Ljava/util/List;");
  static const jfieldID field_cost = env->GetFieldID(type, "cost", "I");
  out = holder_action{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_action_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.action_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_preconditions));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.preconditions.items, out.preconditions.count,
                        [&](jobject item, auto& element) { return from_java_holder_condition(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_effects));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.effects.items, out.effects.count,
                        [&](jobject item, auto& element) { return from_java_holder_effect(env, item, element, keep); }))
      return false;
  }
  out.cost = static_cast<decltype(out.cost)>(env->GetIntField(object, field_cost));
  return !env->ExceptionCheck();
}

bool from_java_holder_planning_request(JNIEnv* env, jobject object, holder_planning_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/PlanningRequest");
  if (!type) return false;
  static const jfieldID field_state = env->GetFieldID(type, "state", "Lteam/holder/android/contract/State;");
  static const jfieldID field_goal = env->GetFieldID(type, "goal", "Lteam/holder/android/contract/Goal;");
  static const jfieldID field_actions = env->GetFieldID(type, "actions", "Ljava/util/List;");
  static const jfieldID field_max_expansions = env->GetFieldID(type, "maxExpansions", "I");
  out = holder_planning_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_state));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_state(env, item, out.state, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_goal));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_goal(env, item, out.goal, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_actions));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.actions.items, out.actions.count,
                        [&](jobject item, auto& element) { return from_java_holder_action(env, item, element, keep); }))
      return false;
  }
  out.max_expansions = static_cast<decltype(out.max_expansions)>(env->GetIntField(object, field_max_expansions));
  return !env->ExceptionCheck();
}

bool from_java_holder_tokenize_request(JNIEnv* env, jobject object, holder_tokenize_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/TokenizeRequest");
  if (!type) return false;
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_scheme = env->GetFieldID(type, "scheme", "Lteam/holder/android/contract/TokenizeRequestScheme;");
  out = holder_tokenize_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_scheme));
    if (env->ExceptionCheck()) return false;
    out.scheme = item ? static_cast<holder_tokenize_request_scheme>(ordinal(env, item) + 1) : static_cast<holder_tokenize_request_scheme>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_segment_request(JNIEnv* env, jobject object, holder_segment_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/SegmentRequest");
  if (!type) return false;
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  out = holder_segment_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_merge_text_request(JNIEnv* env, jobject object, holder_merge_text_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MergeTextRequest");
  if (!type) return false;
  static const jfieldID field_base = env->GetFieldID(type, "base", "Ljava/lang/String;");
  static const jfieldID field_mine = env->GetFieldID(type, "mine", "Ljava/lang/String;");
  static const jfieldID field_theirs = env->GetFieldID(type, "theirs", "Ljava/lang/String;");
  out = holder_merge_text_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_base));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.base)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_mine));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.mine)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_theirs));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.theirs)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_keyphrase_request(JNIEnv* env, jobject object, holder_keyphrase_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/KeyphraseRequest");
  if (!type) return false;
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_format = env->GetFieldID(type, "format", "Lteam/holder/android/contract/KeyphraseRequestFormat;");
  static const jfieldID field_limit = env->GetFieldID(type, "limit", "I");
  static const jfieldID field_max_words = env->GetFieldID(type, "maxWords", "I");
  out = holder_keyphrase_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_format));
    if (env->ExceptionCheck()) return false;
    out.format = item ? static_cast<holder_keyphrase_request_format>(ordinal(env, item) + 1) : static_cast<holder_keyphrase_request_format>(0);
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>(env->GetIntField(object, field_limit));
    out.limit = held;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.max_words)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.max_words)>>>(env->GetIntField(object, field_max_words));
    out.max_words = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_storage_location(JNIEnv* env, jobject object, holder_new_storage_location& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewStorageLocation");
  if (!type) return false;
  static const jfieldID field_location_id = env->GetFieldID(type, "locationId", "Ljava/lang/String;");
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_provider = env->GetFieldID(type, "provider", "Lteam/holder/android/contract/NewStorageLocationProvider;");
  static const jfieldID field_configuration = env->GetFieldID(type, "configuration", "Ljava/util/Map;");
  static const jfieldID field_created_at = env->GetFieldID(type, "createdAt", "Ljava/lang/Long;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  out = holder_new_storage_location{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_location_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.location_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_provider));
    if (env->ExceptionCheck()) return false;
    out.provider = item ? static_cast<holder_new_storage_location_provider>(ordinal(env, item) + 1) : static_cast<holder_new_storage_location_provider>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_configuration));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_location_configuration>();
      if (!from_java_text_map(env, item, keep, (*held))) return false;
      out.configuration = held;
    } else {
      out.configuration = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_created_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.created_at)>>>>();
      *held = unbox_int64(env, item);
      out.created_at = held;
    } else {
      out.created_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_storage_location_update(JNIEnv* env, jobject object, holder_storage_location_update& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/StorageLocationUpdate");
  if (!type) return false;
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_configuration = env->GetFieldID(type, "configuration", "Ljava/util/Map;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  out = holder_storage_location_update{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_configuration));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_location_configuration>();
      if (!from_java_text_map(env, item, keep, (*held))) return false;
      out.configuration = held;
    } else {
      out.configuration = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_reference_resolve_request(JNIEnv* env, jobject object, holder_card_reference_resolve_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardReferenceResolveRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_reference = env->GetFieldID(type, "reference", "Ljava/lang/String;");
  static const jfieldID field_scope = env->GetFieldID(type, "scope", "Lteam/holder/android/contract/CardReferenceResolveRequestScope;");
  out = holder_card_reference_resolve_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_reference));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.reference)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_scope));
    if (env->ExceptionCheck()) return false;
    out.scope = item ? static_cast<holder_card_reference_resolve_request_scope>(ordinal(env, item) + 1) : static_cast<holder_card_reference_resolve_request_scope>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_reference_candidates_request(JNIEnv* env, jobject object, holder_card_reference_candidates_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardReferenceCandidatesRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_reference = env->GetFieldID(type, "reference", "Ljava/lang/String;");
  static const jfieldID field_match_kind = env->GetFieldID(type, "matchKind", "Lteam/holder/android/contract/CardReferenceCandidatesRequestMatchKind;");
  static const jfieldID field_limit = env->GetFieldID(type, "limit", "I");
  static const jfieldID field_offset = env->GetFieldID(type, "offset", "I");
  out = holder_card_reference_candidates_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_reference));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.reference)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_match_kind));
    if (env->ExceptionCheck()) return false;
    out.match_kind = item ? static_cast<holder_card_reference_candidates_request_match_kind>(ordinal(env, item) + 1) : static_cast<holder_card_reference_candidates_request_match_kind>(0);
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>(env->GetIntField(object, field_limit));
    out.limit = held;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.offset)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.offset)>>>(env->GetIntField(object, field_offset));
    out.offset = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_card(JNIEnv* env, jobject object, holder_new_card& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewCard");
  if (!type) return false;
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  static const jfieldID field_content = env->GetFieldID(type, "content", "Ljava/lang/String;");
  static const jfieldID field_parent_card_id = env->GetFieldID(type, "parentCardId", "Ljava/lang/String;");
  static const jfieldID field_sort_key = env->GetFieldID(type, "sortKey", "Ljava/lang/Double;");
  static const jfieldID field_created_at = env->GetFieldID(type, "createdAt", "Ljava/lang/Long;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  static const jfieldID field_written_by_ai = env->GetFieldID(type, "writtenByAi", "Z");
  static const jfieldID field_card_type = env->GetFieldID(type, "cardType", "Lteam/holder/android/contract/NewCardCardType;");
  out = holder_new_card{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_content));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.content)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_parent_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.parent_card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_sort_key));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.sort_key)>>>>();
      *held = unbox_float64(env, item);
      out.sort_key = held;
    } else {
      out.sort_key = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_created_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.created_at)>>>>();
      *held = unbox_int64(env, item);
      out.created_at = held;
    } else {
      out.created_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.written_by_ai)>>>();
    *held = env->GetBooleanField(object, field_written_by_ai) == JNI_TRUE;
    out.written_by_ai = held;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_type));
    if (env->ExceptionCheck()) return false;
    out.card_type = item ? static_cast<holder_new_card_card_type>(ordinal(env, item) + 1) : static_cast<holder_new_card_card_type>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_update(JNIEnv* env, jobject object, holder_card_update& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardUpdate");
  if (!type) return false;
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  static const jfieldID field_content = env->GetFieldID(type, "content", "Ljava/lang/String;");
  static const jfieldID field_parent_card_id = env->GetFieldID(type, "parentCardId", "Lteam/holder/android/contract/Change;");
  static const jfieldID field_sort_key = env->GetFieldID(type, "sortKey", "Ljava/lang/Double;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  static const jfieldID field_base_revision = env->GetFieldID(type, "baseRevision", "Ljava/lang/String;");
  static const jfieldID field_overwrite = env->GetFieldID(type, "overwrite", "Z");
  out = holder_card_update{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_content));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.content)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_parent_card_id));
    if (env->ExceptionCheck()) return false;
    if (!from_java_change(env, item, keep, out.parent_card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_sort_key));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.sort_key)>>>>();
      *held = unbox_float64(env, item);
      out.sort_key = held;
    } else {
      out.sort_key = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_base_revision));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.base_revision)) return false;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.overwrite)>>>();
    *held = env->GetBooleanField(object, field_overwrite) == JNI_TRUE;
    out.overwrite = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_version_to_keep(JNIEnv* env, jobject object, holder_card_version_to_keep& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardVersionToKeep");
  if (!type) return false;
  static const jfieldID field_replaced_revision = env->GetFieldID(type, "replacedRevision", "Ljava/lang/String;");
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  static const jfieldID field_content = env->GetFieldID(type, "content", "Ljava/lang/String;");
  out = holder_card_version_to_keep{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_replaced_revision));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.replaced_revision)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_content));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.content)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_move(JNIEnv* env, jobject object, holder_card_move& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardMove");
  if (!type) return false;
  static const jfieldID field_intent = env->GetFieldID(type, "intent", "Lteam/holder/android/contract/CardMoveIntent;");
  static const jfieldID field_target_card_id = env->GetFieldID(type, "targetCardId", "Ljava/lang/String;");
  static const jfieldID field_parent_card_id = env->GetFieldID(type, "parentCardId", "Lteam/holder/android/contract/Change;");
  out = holder_card_move{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_intent));
    if (env->ExceptionCheck()) return false;
    out.intent = item ? static_cast<holder_card_move_intent>(ordinal(env, item) + 1) : static_cast<holder_card_move_intent>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.target_card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_parent_card_id));
    if (env->ExceptionCheck()) return false;
    if (!from_java_change(env, item, keep, out.parent_card_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_move_to_project(JNIEnv* env, jobject object, holder_card_move_to_project& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardMoveToProject");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_location_id = env->GetFieldID(type, "locationId", "Ljava/lang/String;");
  out = holder_card_move_to_project{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_location_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.location_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_link(JNIEnv* env, jobject object, holder_new_link& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewLink");
  if (!type) return false;
  static const jfieldID field_target_type = env->GetFieldID(type, "targetType", "Lteam/holder/android/contract/NewLinkTargetType;");
  static const jfieldID field_target_id = env->GetFieldID(type, "targetId", "Ljava/lang/String;");
  static const jfieldID field_target_project_id = env->GetFieldID(type, "targetProjectId", "Ljava/lang/String;");
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Ljava/lang/String;");
  static const jfieldID field_label = env->GetFieldID(type, "label", "Ljava/lang/String;");
  static const jfieldID field_created_at = env->GetFieldID(type, "createdAt", "Ljava/lang/Long;");
  static const jfieldID field_if_absent = env->GetFieldID(type, "ifAbsent", "Ljava/lang/Boolean;");
  out = holder_new_link{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_type));
    if (env->ExceptionCheck()) return false;
    out.target_type = item ? static_cast<holder_new_link_target_type>(ordinal(env, item) + 1) : static_cast<holder_new_link_target_type>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.target_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.target_project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.kind)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_label));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.label)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_created_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.created_at)>>>>();
      *held = unbox_int64(env, item);
      out.created_at = held;
    } else {
      out.created_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_if_absent));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.if_absent)>>>>();
      *held = unbox_bool(env, item);
      out.if_absent = held;
    } else {
      out.if_absent = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_milestone(JNIEnv* env, jobject object, holder_new_milestone& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewMilestone");
  if (!type) return false;
  static const jfieldID field_dates = env->GetFieldID(type, "dates", "Ljava/util/List;");
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Ljava/lang/String;");
  static const jfieldID field_description = env->GetFieldID(type, "description", "Ljava/lang/String;");
  static const jfieldID field_people = env->GetFieldID(type, "people", "Ljava/util/List;");
  static const jfieldID field_resolution = env->GetFieldID(type, "resolution", "Lteam/holder/android/contract/MilestoneResolution;");
  out = holder_new_milestone{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_dates));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.dates.items, out.dates.count,
                        [&](jobject item, auto& element) { return from_java_holder_milestone_date(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.kind)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_description));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.description)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_people));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_milestone_person_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_milestone_person(env, item, element, keep); }))
        return false;
      out.people = held;
    } else {
      out.people = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_resolution));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_milestone_resolution>();
      if (!from_java_holder_milestone_resolution(env, item, *held, keep)) return false;
      out.resolution = held;
    } else {
      out.resolution = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_milestone_update(JNIEnv* env, jobject object, holder_milestone_update& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MilestoneUpdate");
  if (!type) return false;
  static const jfieldID field_dates = env->GetFieldID(type, "dates", "Ljava/util/List;");
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Lteam/holder/android/contract/Change;");
  static const jfieldID field_description = env->GetFieldID(type, "description", "Lteam/holder/android/contract/Change;");
  static const jfieldID field_people = env->GetFieldID(type, "people", "Ljava/util/List;");
  static const jfieldID field_resolution = env->GetFieldID(type, "resolution", "Lteam/holder/android/contract/MilestoneResolution;");
  out = holder_milestone_update{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_dates));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_milestone_date_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_milestone_date(env, item, element, keep); }))
        return false;
      out.dates = held;
    } else {
      out.dates = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    if (!from_java_change(env, item, keep, out.kind)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_description));
    if (env->ExceptionCheck()) return false;
    if (!from_java_change(env, item, keep, out.description)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_people));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_milestone_person_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_milestone_person(env, item, element, keep); }))
        return false;
      out.people = held;
    } else {
      out.people = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_resolution));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_milestone_resolution>();
      if (!from_java_holder_milestone_resolution(env, item, *held, keep)) return false;
      out.resolution = held;
    } else {
      out.resolution = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_asset_import_request(JNIEnv* env, jobject object, holder_asset_import_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/AssetImportRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_card_id = env->GetFieldID(type, "cardId", "Ljava/lang/String;");
  static const jfieldID field_location_id = env->GetFieldID(type, "locationId", "Ljava/lang/String;");
  static const jfieldID field_source_path = env->GetFieldID(type, "sourcePath", "Ljava/lang/String;");
  out = holder_asset_import_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_location_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.location_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source_path));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.source_path)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_resource(JNIEnv* env, jobject object, holder_new_resource& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewResource");
  if (!type) return false;
  static const jfieldID field_resource_id = env->GetFieldID(type, "resourceId", "Ljava/lang/String;");
  static const jfieldID field_type = env->GetFieldID(type, "type", "Ljava/lang/String;");
  static const jfieldID field_label = env->GetFieldID(type, "label", "Ljava/lang/String;");
  static const jfieldID field_metadata = env->GetFieldID(type, "metadata", "Ljava/util/Map;");
  static const jfieldID field_created_at = env->GetFieldID(type, "createdAt", "Ljava/lang/Long;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  out = holder_new_resource{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_resource_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.resource_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_type));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.type)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_label));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.label)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_metadata));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_resource_metadata>();
      if (!from_java_list_map(env, item, keep, (*held))) return false;
      out.metadata = held;
    } else {
      out.metadata = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_created_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.created_at)>>>>();
      *held = unbox_int64(env, item);
      out.created_at = held;
    } else {
      out.created_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_resource_update(JNIEnv* env, jobject object, holder_resource_update& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceUpdate");
  if (!type) return false;
  static const jfieldID field_type = env->GetFieldID(type, "type", "Ljava/lang/String;");
  static const jfieldID field_label = env->GetFieldID(type, "label", "Ljava/lang/String;");
  static const jfieldID field_metadata = env->GetFieldID(type, "metadata", "Ljava/util/Map;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  out = holder_resource_update{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_type));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.type)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_label));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.label)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_metadata));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_resource_metadata>();
      if (!from_java_list_map(env, item, keep, (*held))) return false;
      out.metadata = held;
    } else {
      out.metadata = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_translation(JNIEnv* env, jobject object, holder_new_translation& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewTranslation");
  if (!type) return false;
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/DocumentRevision;");
  static const jfieldID field_target_language = env->GetFieldID(type, "targetLanguage", "Ljava/lang/String;");
  static const jfieldID field_pages = env->GetFieldID(type, "pages", "Ljava/util/List;");
  static const jfieldID field_provenance = env->GetFieldID(type, "provenance", "Lteam/holder/android/contract/TranslationProvenance;");
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  static const jfieldID field_source_title = env->GetFieldID(type, "sourceTitle", "Ljava/lang/String;");
  out = holder_new_translation{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_document_revision(env, item, out.source, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.target_language)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_pages));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.pages.items, out.pages.count,
                        [&](jobject item, auto& element) { return from_java_holder_translation_page(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_provenance));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_translation_provenance(env, item, out.provenance, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.source_title)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_automatic_extraction(JNIEnv* env, jobject object, holder_automatic_extraction& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/AutomaticExtraction");
  if (!type) return false;
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ExtractionSource;");
  static const jfieldID field_provenance = env->GetFieldID(type, "provenance", "Lteam/holder/android/contract/ExtractionProvenance;");
  static const jfieldID field_pages = env->GetFieldID(type, "pages", "Ljava/util/List;");
  static const jfieldID field_ocr = env->GetFieldID(type, "ocr", "Lteam/holder/android/contract/OcrProvenance;");
  static const jfieldID field_defer_blank_pdf_pages = env->GetFieldID(type, "deferBlankPdfPages", "Ljava/lang/Boolean;");
  static const jfieldID field_base_revision = env->GetFieldID(type, "baseRevision", "Ljava/lang/String;");
  static const jfieldID field_page_layout_title = env->GetFieldID(type, "pageLayoutTitle", "Ljava/lang/String;");
  out = holder_automatic_extraction{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_extraction_source(env, item, out.source, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_provenance));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_extraction_provenance(env, item, out.provenance, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_pages));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.pages.items, out.pages.count,
                        [&](jobject item, auto& element) { return from_java_holder_extraction_page(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_ocr));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_ocr_provenance>();
      if (!from_java_holder_ocr_provenance(env, item, *held, keep)) return false;
      out.ocr = held;
    } else {
      out.ocr = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_defer_blank_pdf_pages));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.defer_blank_pdf_pages)>>>>();
      *held = unbox_bool(env, item);
      out.defer_blank_pdf_pages = held;
    } else {
      out.defer_blank_pdf_pages = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_base_revision));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.base_revision)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_page_layout_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.page_layout_title)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_project(JNIEnv* env, jobject object, holder_new_project& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewProject");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_root_path = env->GetFieldID(type, "rootPath", "Ljava/lang/String;");
  static const jfieldID field_git_remote_url = env->GetFieldID(type, "gitRemoteUrl", "Ljava/lang/String;");
  static const jfieldID field_git_provider = env->GetFieldID(type, "gitProvider", "Ljava/lang/String;");
  static const jfieldID field_privacy_mode = env->GetFieldID(type, "privacyMode", "Lteam/holder/android/contract/NewProjectPrivacyMode;");
  static const jfieldID field_created_at = env->GetFieldID(type, "createdAt", "Ljava/lang/Long;");
  static const jfieldID field_updated_at = env->GetFieldID(type, "updatedAt", "Ljava/lang/Long;");
  static const jfieldID field_id_scheme = env->GetFieldID(type, "idScheme", "Lteam/holder/android/contract/NewProjectIdScheme;");
  out = holder_new_project{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_root_path));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.root_path)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_git_remote_url));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.git_remote_url)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_git_provider));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.git_provider)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_privacy_mode));
    if (env->ExceptionCheck()) return false;
    out.privacy_mode = item ? static_cast<holder_new_project_privacy_mode>(ordinal(env, item) + 1) : static_cast<holder_new_project_privacy_mode>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_created_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.created_at)>>>>();
      *held = unbox_int64(env, item);
      out.created_at = held;
    } else {
      out.created_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_updated_at));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.updated_at)>>>>();
      *held = unbox_int64(env, item);
      out.updated_at = held;
    } else {
      out.updated_at = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_id_scheme));
    if (env->ExceptionCheck()) return false;
    out.id_scheme = item ? static_cast<holder_new_project_id_scheme>(ordinal(env, item) + 1) : static_cast<holder_new_project_id_scheme>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_project_update(JNIEnv* env, jobject object, holder_project_update& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectUpdate");
  if (!type) return false;
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_git_remote_url = env->GetFieldID(type, "gitRemoteUrl", "Lteam/holder/android/contract/Change;");
  static const jfieldID field_git_provider = env->GetFieldID(type, "gitProvider", "Lteam/holder/android/contract/Change;");
  out = holder_project_update{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_git_remote_url));
    if (env->ExceptionCheck()) return false;
    if (!from_java_change(env, item, keep, out.git_remote_url)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_git_provider));
    if (env->ExceptionCheck()) return false;
    if (!from_java_change(env, item, keep, out.git_provider)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_project_settings_update(JNIEnv* env, jobject object, holder_project_settings_update& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ProjectSettingsUpdate");
  if (!type) return false;
  static const jfieldID field_card_titles_in_git_history = env->GetFieldID(type, "cardTitlesInGitHistory", "Ljava/lang/Boolean;");
  out = holder_project_settings_update{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_titles_in_git_history));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.card_titles_in_git_history)>>>>();
      *held = unbox_bool(env, item);
      out.card_titles_in_git_history = held;
    } else {
      out.card_titles_in_git_history = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_hierarchy_repair_request(JNIEnv* env, jobject object, holder_hierarchy_repair_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/HierarchyRepairRequest");
  if (!type) return false;
  static const jfieldID field_apply = env->GetFieldID(type, "apply", "Z");
  out = holder_hierarchy_repair_request{};
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.apply)>>>();
    *held = env->GetBooleanField(object, field_apply) == JNI_TRUE;
    out.apply = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_rebuild_request(JNIEnv* env, jobject object, holder_rebuild_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RebuildRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  out = holder_rebuild_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_recovery_snapshot_restore(JNIEnv* env, jobject object, holder_recovery_snapshot_restore& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoverySnapshotRestore");
  if (!type) return false;
  static const jfieldID field_project_name = env->GetFieldID(type, "projectName", "Ljava/lang/String;");
  static const jfieldID field_privacy_mode = env->GetFieldID(type, "privacyMode", "Lteam/holder/android/contract/RecoverySnapshotRestorePrivacyMode;");
  static const jfieldID field_snapshot = env->GetFieldID(type, "snapshot", "Ljava/lang/String;");
  static const jfieldID field_commit_message = env->GetFieldID(type, "commitMessage", "Ljava/lang/String;");
  out = holder_recovery_snapshot_restore{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_privacy_mode));
    if (env->ExceptionCheck()) return false;
    out.privacy_mode = item ? static_cast<holder_recovery_snapshot_restore_privacy_mode>(ordinal(env, item) + 1) : static_cast<holder_recovery_snapshot_restore_privacy_mode>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_snapshot));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.snapshot)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_commit_message));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.commit_message)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_backup_restore(JNIEnv* env, jobject object, holder_backup_restore& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/BackupRestore");
  if (!type) return false;
  static const jfieldID field_project_name = env->GetFieldID(type, "projectName", "Ljava/lang/String;");
  static const jfieldID field_privacy_mode = env->GetFieldID(type, "privacyMode", "Lteam/holder/android/contract/BackupRestorePrivacyMode;");
  static const jfieldID field_is_home = env->GetFieldID(type, "isHome", "Z");
  static const jfieldID field_snapshot = env->GetFieldID(type, "snapshot", "Ljava/lang/String;");
  static const jfieldID field_commit = env->GetFieldID(type, "commit", "Ljava/lang/String;");
  static const jfieldID field_synced_commit = env->GetFieldID(type, "syncedCommit", "Ljava/lang/String;");
  static const jfieldID field_commit_message = env->GetFieldID(type, "commitMessage", "Ljava/lang/String;");
  out = holder_backup_restore{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_privacy_mode));
    if (env->ExceptionCheck()) return false;
    out.privacy_mode = item ? static_cast<holder_backup_restore_privacy_mode>(ordinal(env, item) + 1) : static_cast<holder_backup_restore_privacy_mode>(0);
  }
  out.is_home = env->GetBooleanField(object, field_is_home) == JNI_TRUE;
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_snapshot));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.snapshot)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_commit));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.commit)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_synced_commit));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.synced_commit)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_commit_message));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.commit_message)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_recovery_token_export_request(JNIEnv* env, jobject object, holder_recovery_token_export_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoveryTokenExportRequest");
  if (!type) return false;
  static const jfieldID field_pin = env->GetFieldID(type, "pin", "Ljava/lang/String;");
  static const jfieldID field_purpose = env->GetFieldID(type, "purpose", "Lteam/holder/android/contract/RecoveryTokenExportRequestPurpose;");
  out = holder_recovery_token_export_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_pin));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.pin)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_purpose));
    if (env->ExceptionCheck()) return false;
    out.purpose = item ? static_cast<holder_recovery_token_export_request_purpose>(ordinal(env, item) + 1) : static_cast<holder_recovery_token_export_request_purpose>(0);
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_recovery_token_import_request(JNIEnv* env, jobject object, holder_recovery_token_import_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RecoveryTokenImportRequest");
  if (!type) return false;
  static const jfieldID field_pin = env->GetFieldID(type, "pin", "Ljava/lang/String;");
  static const jfieldID field_recovery_token = env->GetFieldID(type, "recoveryToken", "Ljava/lang/String;");
  out = holder_recovery_token_import_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_pin));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.pin)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_recovery_token));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.recovery_token)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_holder_message_read(JNIEnv* env, jobject object, holder_holder_message_read& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/HolderMessageRead");
  if (!type) return false;
  static const jfieldID field_message = env->GetFieldID(type, "message", "Ljava/lang/String;");
  out = holder_holder_message_read{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_message));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.message)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_device_request_message_request(JNIEnv* env, jobject object, holder_device_request_message_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestMessageRequest");
  if (!type) return false;
  static const jfieldID field_request = env->GetFieldID(type, "request", "Lteam/holder/android/contract/DeviceRequest;");
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_project_name = env->GetFieldID(type, "projectName", "Ljava/lang/String;");
  out = holder_device_request_message_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_request));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_device_request(env, item, out.request, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_name)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_device_request_text(JNIEnv* env, jobject object, holder_device_request_text& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestText");
  if (!type) return false;
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  out = holder_device_request_text{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_device_request_issue(JNIEnv* env, jobject object, holder_device_request_issue& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestIssue");
  if (!type) return false;
  static const jfieldID field_author_id = env->GetFieldID(type, "authorId", "J");
  static const jfieldID field_open = env->GetFieldID(type, "open", "Z");
  static const jfieldID field_labels = env->GetFieldID(type, "labels", "Ljava/util/List;");
  static const jfieldID field_body = env->GetFieldID(type, "body", "Ljava/lang/String;");
  out = holder_device_request_issue{};
  out.author_id = static_cast<decltype(out.author_id)>(env->GetLongField(object, field_author_id));
  out.open = env->GetBooleanField(object, field_open) == JNI_TRUE;
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_labels));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.labels.items, out.labels.count,
                        [&](jobject item, const char*& element) { return c_text(env, static_cast<jstring>(item), keep, element); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_body));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.body)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_device_request_check(JNIEnv* env, jobject object, holder_device_request_check& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceRequestCheck");
  if (!type) return false;
  static const jfieldID field_repository = env->GetFieldID(type, "repository", "Ljava/lang/String;");
  static const jfieldID field_shown_author_id = env->GetFieldID(type, "shownAuthorId", "J");
  static const jfieldID field_shown_request = env->GetFieldID(type, "shownRequest", "Lteam/holder/android/contract/DeviceRequest;");
  static const jfieldID field_issue = env->GetFieldID(type, "issue", "Lteam/holder/android/contract/DeviceRequestIssue;");
  static const jfieldID field_automatic = env->GetFieldID(type, "automatic", "Z");
  static const jfieldID field_edited = env->GetFieldID(type, "edited", "Ljava/lang/Boolean;");
  static const jfieldID field_permission = env->GetFieldID(type, "permission", "Ljava/lang/String;");
  out = holder_device_request_check{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_repository));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.repository)) return false;
  }
  out.shown_author_id = static_cast<decltype(out.shown_author_id)>(env->GetLongField(object, field_shown_author_id));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_shown_request));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_device_request(env, item, out.shown_request, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_issue));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_device_request_issue(env, item, out.issue, keep)) return false;
  }
  out.automatic = env->GetBooleanField(object, field_automatic) == JNI_TRUE;
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_edited));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<decltype(out.edited)>>>>();
      *held = unbox_bool(env, item);
      out.edited = held;
    } else {
      out.edited = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_permission));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.permission)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_git_host_account(JNIEnv* env, jobject object, holder_git_host_account& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitHostAccount");
  if (!type) return false;
  static const jfieldID field_account_id = env->GetFieldID(type, "accountId", "J");
  static const jfieldID field_login = env->GetFieldID(type, "login", "Ljava/lang/String;");
  out = holder_git_host_account{};
  out.account_id = static_cast<decltype(out.account_id)>(env->GetLongField(object, field_account_id));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_login));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.login)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_device_key_description_request(JNIEnv* env, jobject object, holder_device_key_description_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/DeviceKeyDescriptionRequest");
  if (!type) return false;
  static const jfieldID field_request = env->GetFieldID(type, "request", "Lteam/holder/android/contract/DeviceRequest;");
  static const jfieldID field_repository = env->GetFieldID(type, "repository", "Ljava/lang/String;");
  static const jfieldID field_account = env->GetFieldID(type, "account", "Lteam/holder/android/contract/GitHostAccount;");
  out = holder_device_key_description_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_request));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_device_request(env, item, out.request, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_repository));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.repository)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_account));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_git_host_account>();
      if (!from_java_holder_git_host_account(env, item, *held, keep)) return false;
      out.account = held;
    } else {
      out.account = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_repository_device_key(JNIEnv* env, jobject object, holder_repository_device_key& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RepositoryDeviceKey");
  if (!type) return false;
  static const jfieldID field_deploy_key_id = env->GetFieldID(type, "deployKeyId", "J");
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  out = holder_repository_device_key{};
  out.deploy_key_id = static_cast<decltype(out.deploy_key_id)>(env->GetLongField(object, field_deploy_key_id));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_repository_device_keys(JNIEnv* env, jobject object, holder_repository_device_keys& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RepositoryDeviceKeys");
  if (!type) return false;
  static const jfieldID field_keys = env->GetFieldID(type, "keys", "Ljava/util/List;");
  out = holder_repository_device_keys{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_keys));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.keys.items, out.keys.count,
                        [&](jobject item, auto& element) { return from_java_holder_repository_device_key(env, item, element, keep); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_leftover_device_key_search(JNIEnv* env, jobject object, holder_leftover_device_key_search& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/LeftoverDeviceKeySearch");
  if (!type) return false;
  static const jfieldID field_keys = env->GetFieldID(type, "keys", "Ljava/util/List;");
  static const jfieldID field_members = env->GetFieldID(type, "members", "Ljava/util/List;");
  out = holder_leftover_device_key_search{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_keys));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.keys.items, out.keys.count,
                        [&](jobject item, auto& element) { return from_java_holder_repository_device_key(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_members));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.members.items, out.members.count,
                        [&](jobject item, auto& element) { return from_java_holder_git_host_account(env, item, element, keep); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_conflict_resolution(JNIEnv* env, jobject object, holder_conflict_resolution& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictResolution");
  if (!type) return false;
  static const jfieldID field_review_token = env->GetFieldID(type, "reviewToken", "Ljava/lang/String;");
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  static const jfieldID field_content = env->GetFieldID(type, "content", "Ljava/lang/String;");
  out = holder_conflict_resolution{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_review_token));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.review_token)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_content));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.content)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_separate_conflict_copy_request(JNIEnv* env, jobject object, holder_separate_conflict_copy_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/SeparateConflictCopyRequest");
  if (!type) return false;
  static const jfieldID field_review_token = env->GetFieldID(type, "reviewToken", "Ljava/lang/String;");
  static const jfieldID field_title = env->GetFieldID(type, "title", "Ljava/lang/String;");
  out = holder_separate_conflict_copy_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_review_token));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.review_token)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_title));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.title)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_conflict_copy_link_target(JNIEnv* env, jobject object, holder_conflict_copy_link_target& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopyLinkTarget");
  if (!type) return false;
  static const jfieldID field_target_project_id = env->GetFieldID(type, "targetProjectId", "Ljava/lang/String;");
  static const jfieldID field_target_type = env->GetFieldID(type, "targetType", "Lteam/holder/android/contract/ConflictCopyLinkTargetTargetType;");
  static const jfieldID field_target_id = env->GetFieldID(type, "targetId", "Ljava/lang/String;");
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Ljava/lang/String;");
  out = holder_conflict_copy_link_target{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.target_project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_type));
    if (env->ExceptionCheck()) return false;
    out.target_type = item ? static_cast<holder_conflict_copy_link_target_target_type>(ordinal(env, item) + 1) : static_cast<holder_conflict_copy_link_target_target_type>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_target_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.target_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.kind)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_conflict_copy_milestone_choice(JNIEnv* env, jobject object, holder_conflict_copy_milestone_choice& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopyMilestoneChoice");
  if (!type) return false;
  static const jfieldID field_milestone_id = env->GetFieldID(type, "milestoneId", "Ljava/lang/String;");
  out = holder_conflict_copy_milestone_choice{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_milestone_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.milestone_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_conflict_copy_tag_choice(JNIEnv* env, jobject object, holder_conflict_copy_tag_choice& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopyTagChoice");
  if (!type) return false;
  static const jfieldID field_tag = env->GetFieldID(type, "tag", "Ljava/lang/String;");
  out = holder_conflict_copy_tag_choice{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_tag));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.tag)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_conflict_copy_child_choice(JNIEnv* env, jobject object, holder_conflict_copy_child_choice& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopyChildChoice");
  if (!type) return false;
  static const jfieldID field_card_id = env->GetFieldID(type, "cardId", "Ljava/lang/String;");
  out = holder_conflict_copy_child_choice{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.card_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_conflict_copy_backlink_source(JNIEnv* env, jobject object, holder_conflict_copy_backlink_source& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ConflictCopyBacklinkSource");
  if (!type) return false;
  static const jfieldID field_source_project_id = env->GetFieldID(type, "sourceProjectId", "Ljava/lang/String;");
  static const jfieldID field_source_id = env->GetFieldID(type, "sourceId", "Ljava/lang/String;");
  static const jfieldID field_kind = env->GetFieldID(type, "kind", "Ljava/lang/String;");
  out = holder_conflict_copy_backlink_source{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.source_project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.source_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_kind));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.kind)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_trash_conflict_copy_request(JNIEnv* env, jobject object, holder_trash_conflict_copy_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/TrashConflictCopyRequest");
  if (!type) return false;
  static const jfieldID field_cleanup_token = env->GetFieldID(type, "cleanupToken", "Ljava/lang/String;");
  static const jfieldID field_carry_links = env->GetFieldID(type, "carryLinks", "Ljava/util/List;");
  static const jfieldID field_carry_milestones = env->GetFieldID(type, "carryMilestones", "Ljava/util/List;");
  static const jfieldID field_carry_tags = env->GetFieldID(type, "carryTags", "Ljava/util/List;");
  static const jfieldID field_adopt_children = env->GetFieldID(type, "adoptChildren", "Ljava/util/List;");
  static const jfieldID field_retarget_backlinks = env->GetFieldID(type, "retargetBacklinks", "Ljava/util/List;");
  out = holder_trash_conflict_copy_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_cleanup_token));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.cleanup_token)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_carry_links));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_conflict_copy_link_target_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_conflict_copy_link_target(env, item, element, keep); }))
        return false;
      out.carry_links = held;
    } else {
      out.carry_links = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_carry_milestones));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_conflict_copy_milestone_choice_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_conflict_copy_milestone_choice(env, item, element, keep); }))
        return false;
      out.carry_milestones = held;
    } else {
      out.carry_milestones = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_carry_tags));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_conflict_copy_tag_choice_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_conflict_copy_tag_choice(env, item, element, keep); }))
        return false;
      out.carry_tags = held;
    } else {
      out.carry_tags = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_adopt_children));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_conflict_copy_child_choice_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_conflict_copy_child_choice(env, item, element, keep); }))
        return false;
      out.adopt_children = held;
    } else {
      out.adopt_children = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_retarget_backlinks));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_conflict_copy_backlink_source_list>();
      if (!from_java_list(env, item, keep, (*held).items, (*held).count,
                          [&](jobject item, auto& element) { return from_java_holder_conflict_copy_backlink_source(env, item, element, keep); }))
        return false;
      out.retarget_backlinks = held;
    } else {
      out.retarget_backlinks = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_push_options(JNIEnv* env, jobject object, holder_push_options& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/PushOptions");
  if (!type) return false;
  static const jfieldID field_branch = env->GetFieldID(type, "branch", "Ljava/lang/String;");
  static const jfieldID field_set_upstream = env->GetFieldID(type, "setUpstream", "Z");
  out = holder_push_options{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_branch));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.branch)) return false;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.set_upstream)>>>();
    *held = env->GetBooleanField(object, field_set_upstream) == JNI_TRUE;
    out.set_upstream = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_remote_test(JNIEnv* env, jobject object, holder_remote_test& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/RemoteTest");
  if (!type) return false;
  static const jfieldID field_remote_url = env->GetFieldID(type, "remoteUrl", "Ljava/lang/String;");
  out = holder_remote_test{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_remote_url));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.remote_url)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_my_identity_choice(JNIEnv* env, jobject object, holder_my_identity_choice& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MyIdentityChoice");
  if (!type) return false;
  static const jfieldID field_expected_identity_id = env->GetFieldID(type, "expectedIdentityId", "Ljava/lang/String;");
  static const jfieldID field_identity_id = env->GetFieldID(type, "identityId", "Ljava/lang/String;");
  out = holder_my_identity_choice{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_expected_identity_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.expected_identity_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identity_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.identity_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_my_commit_author_choice(JNIEnv* env, jobject object, holder_my_commit_author_choice& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/MyCommitAuthorChoice");
  if (!type) return false;
  static const jfieldID field_expected_revision = env->GetFieldID(type, "expectedRevision", "Ljava/lang/String;");
  static const jfieldID field_mode = env->GetFieldID(type, "mode", "Lteam/holder/android/contract/MyCommitAuthorChoiceMode;");
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_email = env->GetFieldID(type, "email", "Ljava/lang/String;");
  out = holder_my_commit_author_choice{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_expected_revision));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.expected_revision)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_mode));
    if (env->ExceptionCheck()) return false;
    out.mode = item ? static_cast<holder_my_commit_author_choice_mode>(ordinal(env, item) + 1) : static_cast<holder_my_commit_author_choice_mode>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_email));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.email)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_preferred_name(JNIEnv* env, jobject object, holder_preferred_name& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/PreferredName");
  if (!type) return false;
  static const jfieldID field_expected_claim_id = env->GetFieldID(type, "expectedClaimId", "Ljava/lang/String;");
  static const jfieldID field_claim_id = env->GetFieldID(type, "claimId", "Ljava/lang/String;");
  out = holder_preferred_name{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_expected_claim_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.expected_claim_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_claim_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.claim_id)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_claim(JNIEnv* env, jobject object, holder_new_claim& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewClaim");
  if (!type) return false;
  static const jfieldID field_subject = env->GetFieldID(type, "subject", "Lteam/holder/android/contract/ClaimReference;");
  static const jfieldID field_property = env->GetFieldID(type, "property", "Ljava/lang/String;");
  static const jfieldID field_value = env->GetFieldID(type, "value", "Lteam/holder/android/contract/ClaimValue;");
  static const jfieldID field_validity = env->GetFieldID(type, "validity", "Lteam/holder/android/contract/ClaimValidity;");
  static const jfieldID field_asserted_by = env->GetFieldID(type, "assertedBy", "Ljava/lang/String;");
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ClaimReference;");
  static const jfieldID field_corrects = env->GetFieldID(type, "corrects", "Ljava/lang/String;");
  out = holder_new_claim{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_subject));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_claim_reference(env, item, out.subject, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_property));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.property)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_value));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a record is required"); return false; }
    if (!from_java_holder_claim_value(env, item, out.value, keep)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_validity));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_validity>();
      if (!from_java_holder_claim_validity(env, item, *held, keep)) return false;
      out.validity = held;
    } else {
      out.validity = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asserted_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asserted_by)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_reference>();
      if (!from_java_holder_claim_reference(env, item, *held, keep)) return false;
      out.source = held;
    } else {
      out.source = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_corrects));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.corrects)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_git_author_confirmation(JNIEnv* env, jobject object, holder_git_author_confirmation& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorConfirmation");
  if (!type) return false;
  static const jfieldID field_identity_id = env->GetFieldID(type, "identityId", "Ljava/lang/String;");
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_email = env->GetFieldID(type, "email", "Ljava/lang/String;");
  static const jfieldID field_validity = env->GetFieldID(type, "validity", "Lteam/holder/android/contract/ClaimValidity;");
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ClaimReference;");
  static const jfieldID field_asserted_by = env->GetFieldID(type, "assertedBy", "Ljava/lang/String;");
  out = holder_git_author_confirmation{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identity_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.identity_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_email));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.email)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_validity));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_validity>();
      if (!from_java_holder_claim_validity(env, item, *held, keep)) return false;
      out.validity = held;
    } else {
      out.validity = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_reference>();
      if (!from_java_holder_claim_reference(env, item, *held, keep)) return false;
      out.source = held;
    } else {
      out.source = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asserted_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asserted_by)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_reviewed_git_author(JNIEnv* env, jobject object, holder_reviewed_git_author& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ReviewedGitAuthor");
  if (!type) return false;
  static const jfieldID field_name = env->GetFieldID(type, "name", "Ljava/lang/String;");
  static const jfieldID field_email = env->GetFieldID(type, "email", "Ljava/lang/String;");
  static const jfieldID field_expected_claim_ids = env->GetFieldID(type, "expectedClaimIds", "Ljava/util/List;");
  out = holder_reviewed_git_author{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_email));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.email)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_expected_claim_ids));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.expected_claim_ids.items, out.expected_claim_ids.count,
                        [&](jobject item, const char*& element) { return c_text(env, static_cast<jstring>(item), keep, element); }))
      return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_git_author_review(JNIEnv* env, jobject object, holder_git_author_review& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/GitAuthorReview");
  if (!type) return false;
  static const jfieldID field_action = env->GetFieldID(type, "action", "Lteam/holder/android/contract/GitAuthorReviewAction;");
  static const jfieldID field_expected_head_oid = env->GetFieldID(type, "expectedHeadOid", "Ljava/lang/String;");
  static const jfieldID field_authors = env->GetFieldID(type, "authors", "Ljava/util/List;");
  static const jfieldID field_previous_claim_id = env->GetFieldID(type, "previousClaimId", "Ljava/lang/String;");
  static const jfieldID field_identity_id = env->GetFieldID(type, "identityId", "Ljava/lang/String;");
  static const jfieldID field_new_name = env->GetFieldID(type, "newName", "Ljava/lang/String;");
  static const jfieldID field_validity = env->GetFieldID(type, "validity", "Lteam/holder/android/contract/ClaimValidity;");
  static const jfieldID field_asserted_by = env->GetFieldID(type, "assertedBy", "Ljava/lang/String;");
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ClaimReference;");
  out = holder_git_author_review{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_action));
    if (env->ExceptionCheck()) return false;
    out.action = item ? static_cast<holder_git_author_review_action>(ordinal(env, item) + 1) : static_cast<holder_git_author_review_action>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_expected_head_oid));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.expected_head_oid)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_authors));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.authors.items, out.authors.count,
                        [&](jobject item, auto& element) { return from_java_holder_reviewed_git_author(env, item, element, keep); }))
      return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_previous_claim_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.previous_claim_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identity_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.identity_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_new_name));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.new_name)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_validity));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_validity>();
      if (!from_java_holder_claim_validity(env, item, *held, keep)) return false;
      out.validity = held;
    } else {
      out.validity = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asserted_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asserted_by)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_reference>();
      if (!from_java_holder_claim_reference(env, item, *held, keep)) return false;
      out.source = held;
    } else {
      out.source = nullptr;
    }
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_identity_match_proposal(JNIEnv* env, jobject object, holder_identity_match_proposal& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityMatchProposal");
  if (!type) return false;
  static const jfieldID field_other_id = env->GetFieldID(type, "otherId", "Ljava/lang/String;");
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ClaimReference;");
  static const jfieldID field_asserted_by = env->GetFieldID(type, "assertedBy", "Ljava/lang/String;");
  out = holder_identity_match_proposal{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_other_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.other_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_reference>();
      if (!from_java_holder_claim_reference(env, item, *held, keep)) return false;
      out.source = held;
    } else {
      out.source = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asserted_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asserted_by)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_identity_match_review(JNIEnv* env, jobject object, holder_identity_match_review& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/IdentityMatchReview");
  if (!type) return false;
  static const jfieldID field_decision = env->GetFieldID(type, "decision", "Lteam/holder/android/contract/IdentityMatchReviewDecision;");
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ClaimReference;");
  static const jfieldID field_asserted_by = env->GetFieldID(type, "assertedBy", "Ljava/lang/String;");
  out = holder_identity_match_review{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_decision));
    if (env->ExceptionCheck()) return false;
    out.decision = item ? static_cast<holder_identity_match_review_decision>(ordinal(env, item) + 1) : static_cast<holder_identity_match_review_decision>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_reference>();
      if (!from_java_holder_claim_reference(env, item, *held, keep)) return false;
      out.source = held;
    } else {
      out.source = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asserted_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asserted_by)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_resource_credit(JNIEnv* env, jobject object, holder_resource_credit& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/ResourceCredit");
  if (!type) return false;
  static const jfieldID field_field = env->GetFieldID(type, "field", "Ljava/lang/String;");
  static const jfieldID field_index = env->GetFieldID(type, "index", "I");
  static const jfieldID field_text = env->GetFieldID(type, "text", "Ljava/lang/String;");
  out = holder_resource_credit{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_field));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.field)) return false;
  }
  out.index = static_cast<decltype(out.index)>(env->GetIntField(object, field_index));
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_text));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.text)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_new_resource_attribution(JNIEnv* env, jobject object, holder_new_resource_attribution& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/NewResourceAttribution");
  if (!type) return false;
  static const jfieldID field_identity_id = env->GetFieldID(type, "identityId", "Ljava/lang/String;");
  static const jfieldID field_role = env->GetFieldID(type, "role", "Lteam/holder/android/contract/NewResourceAttributionRole;");
  static const jfieldID field_credit = env->GetFieldID(type, "credit", "Lteam/holder/android/contract/ResourceCredit;");
  static const jfieldID field_source = env->GetFieldID(type, "source", "Lteam/holder/android/contract/ClaimReference;");
  static const jfieldID field_asserted_by = env->GetFieldID(type, "assertedBy", "Ljava/lang/String;");
  static const jfieldID field_replaces = env->GetFieldID(type, "replaces", "Ljava/lang/String;");
  out = holder_new_resource_attribution{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_identity_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.identity_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_role));
    if (env->ExceptionCheck()) return false;
    out.role = item ? static_cast<holder_new_resource_attribution_role>(ordinal(env, item) + 1) : static_cast<holder_new_resource_attribution_role>(0);
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_credit));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_resource_credit>();
      if (!from_java_holder_resource_credit(env, item, *held, keep)) return false;
      out.credit = held;
    } else {
      out.credit = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_source));
    if (env->ExceptionCheck()) return false;
    if (item) {
      auto* held = keep.make<holder_claim_reference>();
      if (!from_java_holder_claim_reference(env, item, *held, keep)) return false;
      out.source = held;
    } else {
      out.source = nullptr;
    }
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_asserted_by));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.asserted_by)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_replaces));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.replaces)) return false;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_term_statistics_request(JNIEnv* env, jobject object, holder_term_statistics_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/TermStatisticsRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_terms = env->GetFieldID(type, "terms", "Ljava/util/List;");
  static const jfieldID field_budget_ms = env->GetFieldID(type, "budgetMs", "I");
  out = holder_term_statistics_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_terms));
    if (env->ExceptionCheck()) return false;
    if (!item) { fail(env, "a collection is required"); return false; }
    if (!from_java_list(env, item, keep, out.terms.items, out.terms.count,
                        [&](jobject item, const char*& element) { return c_text(env, static_cast<jstring>(item), keep, element); }))
      return false;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>(env->GetIntField(object, field_budget_ms));
    out.budget_ms = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_keyphrases_request(JNIEnv* env, jobject object, holder_card_keyphrases_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardKeyphrasesRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_card_id = env->GetFieldID(type, "cardId", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_limit = env->GetFieldID(type, "limit", "I");
  static const jfieldID field_max_words = env->GetFieldID(type, "maxWords", "I");
  static const jfieldID field_budget_ms = env->GetFieldID(type, "budgetMs", "I");
  out = holder_card_keyphrases_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>(env->GetIntField(object, field_limit));
    out.limit = held;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.max_words)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.max_words)>>>(env->GetIntField(object, field_max_words));
    out.max_words = held;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>(env->GetIntField(object, field_budget_ms));
    out.budget_ms = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_similar_cards_request(JNIEnv* env, jobject object, holder_similar_cards_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/SimilarCardsRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_card_id = env->GetFieldID(type, "cardId", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_limit = env->GetFieldID(type, "limit", "I");
  static const jfieldID field_budget_ms = env->GetFieldID(type, "budgetMs", "I");
  out = holder_similar_cards_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>(env->GetIntField(object, field_limit));
    out.limit = held;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>(env->GetIntField(object, field_budget_ms));
    out.budget_ms = held;
  }
  return !env->ExceptionCheck();
}

bool from_java_holder_card_connections_request(JNIEnv* env, jobject object, holder_card_connections_request& out, Keep& keep) {
  static const jclass type = global_class(env, "team/holder/android/contract/CardConnectionsRequest");
  if (!type) return false;
  static const jfieldID field_project_id = env->GetFieldID(type, "projectId", "Ljava/lang/String;");
  static const jfieldID field_card_id = env->GetFieldID(type, "cardId", "Ljava/lang/String;");
  static const jfieldID field_language = env->GetFieldID(type, "language", "Ljava/lang/String;");
  static const jfieldID field_limit = env->GetFieldID(type, "limit", "I");
  static const jfieldID field_budget_ms = env->GetFieldID(type, "budgetMs", "I");
  out = holder_card_connections_request{};
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_project_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.project_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_card_id));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.card_id)) return false;
  }
  {
    Locals locals(env);
    jobject item = locals.add(env->GetObjectField(object, field_language));
    if (env->ExceptionCheck()) return false;
    if (!c_text(env, static_cast<jstring>(item), keep, out.language)) return false;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.limit)>>>(env->GetIntField(object, field_limit));
    out.limit = held;
  }
  {
    auto* held = keep.make<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>();
    *held = static_cast<std::remove_cv_t<std::remove_pointer_t<decltype(out.budget_ms)>>>(env->GetIntField(object, field_budget_ms));
    out.budget_ms = held;
  }
  return !env->ExceptionCheck();
}

}  // namespace

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Runtime_version(JNIEnv* env, jobject) {
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_core_version* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_version(
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_core_version(env, (*out));
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Runtime_configureGitHome(JNIEnv* env, jobject, jstring a_path) {
  Keep keep;
  const char* p_path = nullptr;
  if (!c_text(env, a_path, keep, p_path)) return ;
  holder_error* error = nullptr;
  const int status = holder_configure_git_home(
      p_path,
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Runtime_configureGitCertificates(JNIEnv* env, jobject, jstring a_path) {
  Keep keep;
  const char* p_path = nullptr;
  if (!c_text(env, a_path, keep, p_path)) return ;
  holder_error* error = nullptr;
  const int status = holder_configure_git_certificates(
      p_path,
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Runtime_trustGitServer(JNIEnv* env, jobject, jstring a_host, jint a_port, jstring a_key) {
  Keep keep;
  const char* p_host = nullptr;
  if (!c_text(env, a_host, keep, p_host)) return ;
  const int32_t p_port = static_cast<int32_t>(a_port);
  const char* p_key = nullptr;
  if (!c_text(env, a_key, keep, p_key)) return ;
  holder_error* error = nullptr;
  const int status = holder_trust_git_server(
      p_host,
      p_port,
      p_key,
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}

extern "C" JNIEXPORT jlong JNICALL
Java_team_holder_android_contract_Runtime_contextOpen(JNIEnv* env, jobject, jstring a_data_dir, jstring a_schema_sql) {
  Keep keep;
  const char* p_data_dir = nullptr;
  if (!c_text(env, a_data_dir, keep, p_data_dir)) return 0;
  const char* p_schema_sql = nullptr;
  if (!c_text(env, a_schema_sql, keep, p_schema_sql)) return 0;
  holder_context* opened = nullptr;
  holder_error* error = nullptr;
  const int status = holder_context_open(
      p_data_dir,
      p_schema_sql,
      &opened, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return 0; }
  return static_cast<jlong>(reinterpret_cast<intptr_t>(opened));
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Runtime_contextDestroy(JNIEnv*, jobject, jlong context_handle) {
  if (context_handle) holder_context_destroy(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Runtime_databaseRebuild(JNIEnv* env, jobject, jstring a_data_dir, jstring a_schema_sql, jboolean a_dry_run) {
  Keep keep;
  const char* p_data_dir = nullptr;
  if (!c_text(env, a_data_dir, keep, p_data_dir)) return nullptr;
  const char* p_schema_sql = nullptr;
  if (!c_text(env, a_schema_sql, keep, p_schema_sql)) return nullptr;
  const bool p_dry_run = a_dry_run == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_database_rebuild_report* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_database_rebuild(
      p_data_dir,
      p_schema_sql,
      p_dry_run,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_database_rebuild_report(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Planning_planActions(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_planning_request>();
  if (!from_java_holder_planning_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_plan* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_plan_actions(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_plan(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Text_tokenize(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_tokenize_request>();
  if (!from_java_holder_tokenize_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_tokenization* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_tokenize(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_tokenization(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Text_segment(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_segment_request>();
  if (!from_java_holder_segment_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_segmentation* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_segment(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_segmentation(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Text_mergeText(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_merge_text_request>();
  if (!from_java_holder_merge_text_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_merged_text* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_merge_text(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_merged_text(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Text_extractKeyphrases(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_keyphrase_request>();
  if (!from_java_holder_keyphrase_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_keyphrases* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_extract_keyphrases(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_keyphrases(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Locations_listStorageLocations(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_storage_location_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_storage_locations(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_storage_location_list(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Locations_getStorageLocation(JNIEnv* env, jobject, jlong context_handle, jstring a_location_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_location_id = nullptr;
  if (!c_text(env, a_location_id, keep, p_location_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_storage_location* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_storage_location(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_location_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_storage_location(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Locations_createStorageLocation(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_new_storage_location>();
  if (!from_java_holder_new_storage_location(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_storage_location* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_create_storage_location(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_storage_location(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Locations_updateStorageLocation(JNIEnv* env, jobject, jlong context_handle, jstring a_location_id, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_location_id = nullptr;
  if (!c_text(env, a_location_id, keep, p_location_id)) return nullptr;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_storage_location_update>();
  if (!from_java_holder_storage_location_update(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_storage_location* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_update_storage_location(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_location_id,
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_storage_location(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Locations_deleteStorageLocation(JNIEnv* env, jobject, jlong context_handle, jstring a_location_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_location_id = nullptr;
  if (!c_text(env, a_location_id, keep, p_location_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_location_delete_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_delete_storage_location(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_location_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_location_delete_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_getCard(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_getCardMetadata(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_metadata* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card_metadata(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_metadata(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_getCardAnyState(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_metadata* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card_any_state(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_metadata(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_getCardBreadcrumbs(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_breadcrumb_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card_breadcrumbs(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_card_breadcrumb(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_getCardNeighbours(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_neighbours* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card_neighbours(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_neighbours(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_resolveCardReference(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_card_reference_resolve_request>();
  if (!from_java_holder_card_reference_resolve_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_reference_resolve_data* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_resolve_card_reference(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_reference_resolve_data(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_listCardReferenceCandidates(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_card_reference_candidates_request>();
  if (!from_java_holder_card_reference_candidates_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_reference_candidate_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_reference_candidates(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_reference_candidate_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_listCards(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_parent, jstring a_tag, jobject a_order, jint a_limit, jstring a_cursor, jboolean a_include_content, jboolean a_include_child_count, jobject a_card_type) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  holder_list_cards_parent p_parent{};
  if (a_parent) {
    static const jclass choice_1 = global_class(env, "team/holder/android/contract/ListCardsParent$Roots");
    static const jclass text_class = global_class(env, "team/holder/android/contract/ListCardsParent$CardId");
    static const jfieldID text_field = env->GetFieldID(text_class, "value", "Ljava/lang/String;");
    if (env->IsInstanceOf(a_parent, choice_1)) p_parent.kind = HOLDER_LIST_CARDS_PARENT_ROOTS;
    else {
      auto text = static_cast<jstring>(env->GetObjectField(a_parent, text_field));
      const bool converted = c_text(env, text, keep, p_parent.card_id);
      if (text) env->DeleteLocalRef(text);
      if (!converted) return nullptr;
      p_parent.kind = HOLDER_LIST_CARDS_PARENT_CARD_ID;
    }
  }
  const char* p_tag = nullptr;
  if (!c_text(env, a_tag, keep, p_tag)) return nullptr;
  const holder_list_cards_order p_order = a_order ? static_cast<holder_list_cards_order>(ordinal(env, a_order) + 1) : static_cast<holder_list_cards_order>(0);
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  const bool p_include_content = a_include_content == JNI_TRUE;
  const bool p_include_child_count = a_include_child_count == JNI_TRUE;
  const holder_list_cards_card_type p_card_type = a_card_type ? static_cast<holder_list_cards_card_type>(ordinal(env, a_card_type) + 1) : static_cast<holder_list_cards_card_type>(0);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_list_item_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_cards(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_parent,
      p_tag,
      p_order,
      p_limit,
      p_cursor,
      p_include_content,
      p_include_child_count,
      p_card_type,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_list_item_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_createCard(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_card) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_card) { fail(env, "card is required"); return nullptr; }
  auto* p_card = keep.make<holder_new_card>();
  if (!from_java_holder_new_card(env, a_card, *p_card, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_create_card(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_updateCard(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_update) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  if (!a_update) { fail(env, "update is required"); return nullptr; }
  auto* p_update = keep.make<holder_card_update>();
  if (!from_java_holder_card_update(env, a_update, *p_update, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_update_card(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_update,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_keepBothCardVersions(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_version) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  if (!a_version) { fail(env, "version is required"); return nullptr; }
  auto* p_version = keep.make<holder_card_version_to_keep>();
  if (!from_java_holder_card_version_to_keep(env, a_version, *p_version, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_kept_card_versions* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_keep_both_card_versions(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_version,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_kept_card_versions(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_trashCard(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_children) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const holder_trash_card_children p_children = a_children ? static_cast<holder_trash_card_children>(ordinal(env, a_children) + 1) : static_cast<holder_trash_card_children>(0);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_trash_card(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_children,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_restoreCard(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_card(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_moveCard(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_move) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  if (!a_move) { fail(env, "move is required"); return nullptr; }
  auto* p_move = keep.make<holder_card_move>();
  if (!from_java_holder_card_move(env, a_move, *p_move, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_move_card(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_move,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_moveCardToProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_destination) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  if (!a_destination) { fail(env, "destination is required"); return nullptr; }
  auto* p_destination = keep.make<holder_card_move_to_project>();
  if (!from_java_holder_card_move_to_project(env, a_destination, *p_destination, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_cards_moved* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_move_card_to_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_destination,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_cards_moved(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_addCardTag(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_tag) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_tag = nullptr;
  if (!c_text(env, a_tag, keep, p_tag)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_add_card_tag(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_tag,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_removeCardTag(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_tag) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_tag = nullptr;
  if (!c_text(env, a_tag, keep, p_tag)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_remove_card_tag(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_tag,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Cards_listProjectTags(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_tag_count_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_project_tags(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_tag_count(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Links_listLinkKinds(JNIEnv* env, jobject, jlong context_handle) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link_kind_labels_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_link_kinds(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_link_kind_labels(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Links_listCardLinks(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jboolean a_include_deleted) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const bool p_include_deleted = a_include_deleted == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_links(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_include_deleted,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Links_listCardBacklinks(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_scope, jboolean a_include_deleted) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const holder_list_card_backlinks_scope p_scope = a_scope ? static_cast<holder_list_card_backlinks_scope>(ordinal(env, a_scope) + 1) : static_cast<holder_list_card_backlinks_scope>(0);
  const bool p_include_deleted = a_include_deleted == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_backlinks(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_scope,
      p_include_deleted,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Links_addCardLink(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_link) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  if (!a_link) { fail(env, "link is required"); return nullptr; }
  auto* p_link = keep.make<holder_new_link>();
  if (!from_java_holder_new_link(env, a_link, *p_link, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_add_card_link(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_link,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_link(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Links_removeCardLink(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_target_type, jstring a_target_id, jstring a_kind, jstring a_target_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const holder_remove_card_link_target_type p_target_type = a_target_type ? static_cast<holder_remove_card_link_target_type>(ordinal(env, a_target_type) + 1) : static_cast<holder_remove_card_link_target_type>(0);
  const char* p_target_id = nullptr;
  if (!c_text(env, a_target_id, keep, p_target_id)) return nullptr;
  const char* p_kind = nullptr;
  if (!c_text(env, a_kind, keep, p_kind)) return nullptr;
  const char* p_target_project_id = nullptr;
  if (!c_text(env, a_target_project_id, keep, p_target_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_remove_card_link(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_target_type,
      p_target_id,
      p_kind,
      p_target_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_listCardMilestones(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_milestones(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_addCardMilestone(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jobject a_milestone) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  if (!a_milestone) { fail(env, "milestone is required"); return nullptr; }
  auto* p_milestone = keep.make<holder_new_milestone>();
  if (!from_java_holder_new_milestone(env, a_milestone, *p_milestone, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_add_card_milestone(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_milestone,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_milestone(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_updateCardMilestone(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_milestone_id, jobject a_update) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_milestone_id = nullptr;
  if (!c_text(env, a_milestone_id, keep, p_milestone_id)) return nullptr;
  if (!a_update) { fail(env, "update is required"); return nullptr; }
  auto* p_update = keep.make<holder_milestone_update>();
  if (!from_java_holder_milestone_update(env, a_update, *p_update, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_update_card_milestone(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_milestone_id,
      p_update,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_milestone(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_removeCardMilestone(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_milestone_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_milestone_id = nullptr;
  if (!c_text(env, a_milestone_id, keep, p_milestone_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_remove_card_milestone(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_milestone_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_listIdentityMilestones(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jobject a_role, jstring a_counterpart_id, jobject a_outcome, jstring a_kind, jstring a_date_role, jstring a_first_day, jstring a_last_day, jobject a_first_instant, jobject a_last_instant, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  const holder_list_identity_milestones_role p_role = a_role ? static_cast<holder_list_identity_milestones_role>(ordinal(env, a_role) + 1) : static_cast<holder_list_identity_milestones_role>(0);
  const char* p_counterpart_id = nullptr;
  if (!c_text(env, a_counterpart_id, keep, p_counterpart_id)) return nullptr;
  const holder_list_identity_milestones_outcome p_outcome = a_outcome ? static_cast<holder_list_identity_milestones_outcome>(ordinal(env, a_outcome) + 1) : static_cast<holder_list_identity_milestones_outcome>(0);
  const char* p_kind = nullptr;
  if (!c_text(env, a_kind, keep, p_kind)) return nullptr;
  const char* p_date_role = nullptr;
  if (!c_text(env, a_date_role, keep, p_date_role)) return nullptr;
  const char* p_first_day = nullptr;
  if (!c_text(env, a_first_day, keep, p_first_day)) return nullptr;
  const char* p_last_day = nullptr;
  if (!c_text(env, a_last_day, keep, p_last_day)) return nullptr;
  int64_t* p_first_instant = nullptr;
  if (a_first_instant) {
    p_first_instant = keep.make<int64_t>();
    *p_first_instant = unbox_int64(env, a_first_instant);
  }
  int64_t* p_last_instant = nullptr;
  if (a_last_instant) {
    p_last_instant = keep.make<int64_t>();
    *p_last_instant = unbox_int64(env, a_last_instant);
  }
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_identity_milestones(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_role,
      p_counterpart_id,
      p_outcome,
      p_kind,
      p_date_role,
      p_first_day,
      p_last_day,
      p_first_instant,
      p_last_instant,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_milestone_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_listMilestonesByDay(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_first_day, jstring a_last_day, jstring a_role) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_first_day = nullptr;
  if (!c_text(env, a_first_day, keep, p_first_day)) return nullptr;
  const char* p_last_day = nullptr;
  if (!c_text(env, a_last_day, keep, p_last_day)) return nullptr;
  const char* p_role = nullptr;
  if (!c_text(env, a_role, keep, p_role)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_milestones_by_day(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_first_day,
      p_last_day,
      p_role,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_listMilestonesByInstant(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jlong a_first_instant, jlong a_last_instant, jstring a_role) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const int64_t p_first_instant = static_cast<int64_t>(a_first_instant);
  const int64_t p_last_instant = static_cast<int64_t>(a_last_instant);
  const char* p_role = nullptr;
  if (!c_text(env, a_role, keep, p_role)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_milestone_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_milestones_by_instant(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_first_instant,
      p_last_instant,
      p_role,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_milestone(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Milestones_getCalendar(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_first_day, jstring a_last_day, jstring a_time_zone, jboolean a_include_cards) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_first_day = nullptr;
  if (!c_text(env, a_first_day, keep, p_first_day)) return nullptr;
  const char* p_last_day = nullptr;
  if (!c_text(env, a_last_day, keep, p_last_day)) return nullptr;
  const char* p_time_zone = nullptr;
  if (!c_text(env, a_time_zone, keep, p_time_zone)) return nullptr;
  bool v_include_cards = a_include_cards == JNI_TRUE;
  const bool* p_include_cards = &v_include_cards;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_calendar* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_calendar(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_first_day,
      p_last_day,
      p_time_zone,
      p_include_cards,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_calendar(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_importAssetFile(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_asset_import_request>();
  if (!from_java_holder_asset_import_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_asset_import* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_import_asset_file(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_asset_import(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_retrieveAssetFile(JNIEnv* env, jobject, jlong context_handle, jstring a_resource_id, jstring a_asset_id, jstring a_placement_id, jstring a_destination_path) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  const char* p_asset_id = nullptr;
  if (!c_text(env, a_asset_id, keep, p_asset_id)) return nullptr;
  const char* p_placement_id = nullptr;
  if (!c_text(env, a_placement_id, keep, p_placement_id)) return nullptr;
  const char* p_destination_path = nullptr;
  if (!c_text(env, a_destination_path, keep, p_destination_path)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_asset_file* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_retrieve_asset_file(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_resource_id,
      p_asset_id,
      p_placement_id,
      p_destination_path,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_asset_file(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_listResources(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_resources(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_resource(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_getResource(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_resource(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_createResource(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_resource) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_resource) { fail(env, "resource is required"); return nullptr; }
  auto* p_resource = keep.make<holder_new_resource>();
  if (!from_java_holder_new_resource(env, a_resource, *p_resource, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_create_resource(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_updateResource(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jobject a_update) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  if (!a_update) { fail(env, "update is required"); return nullptr; }
  auto* p_update = keep.make<holder_resource_update>();
  if (!from_java_holder_resource_update(env, a_update, *p_update, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_update_resource(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_update,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_deleteResource(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_delete_resource(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_listResourceBacklinks(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jboolean a_include_deleted) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  const bool p_include_deleted = a_include_deleted == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_resource_backlinks(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_include_deleted,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_listCardResources(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_resources(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_resource(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_attachCardResource(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_resource_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_attach_card_resource(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_resource_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_resource(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Resources_detachCardResource(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_resource_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_detach_card_resource(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_resource_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_resource(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_createTranslation(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_translation) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_translation) { fail(env, "translation is required"); return nullptr; }
  auto* p_translation = keep.make<holder_new_translation>();
  if (!from_java_holder_new_translation(env, a_translation, *p_translation, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_translation* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_create_translation(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_translation,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_translation(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_getTranslation(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_translation* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_translation(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_translation(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_listExtractionTranslations(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_extraction_id, jstring a_target_language) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_extraction_id = nullptr;
  if (!c_text(env, a_extraction_id, keep, p_extraction_id)) return nullptr;
  const char* p_target_language = nullptr;
  if (!c_text(env, a_target_language, keep, p_target_language)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_translation_reference_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_extraction_translations(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_extraction_id,
      p_target_language,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_translation_reference(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_saveAutomaticExtraction(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_automatic_extraction>();
  if (!from_java_holder_automatic_extraction(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_extraction_save_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_save_automatic_extraction(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_extraction_save_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_getDeferredPdfOcr(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_source) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_source) { fail(env, "source is required"); return nullptr; }
  auto* p_source = keep.make<holder_extraction_source>();
  if (!from_java_holder_extraction_source(env, a_source, *p_source, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_deferred_pdf_ocr* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_deferred_pdf_ocr(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_source,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_deferred_pdf_ocr(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_pinExtraction(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_extraction_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_extraction_id = nullptr;
  if (!c_text(env, a_extraction_id, keep, p_extraction_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_pinned_extraction* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_pin_extraction(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_extraction_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_pinned_extraction(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_pendingAutomaticTranslation(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_extraction_id, jstring a_target_language) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_extraction_id = nullptr;
  if (!c_text(env, a_extraction_id, keep, p_extraction_id)) return nullptr;
  const char* p_target_language = nullptr;
  if (!c_text(env, a_target_language, keep, p_target_language)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_automatic_translation_source* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_pending_automatic_translation(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_extraction_id,
      p_target_language,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_automatic_translation_source(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_saveAutomaticTranslation(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_translation) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_translation) { fail(env, "translation is required"); return nullptr; }
  auto* p_translation = keep.make<holder_new_translation>();
  if (!from_java_holder_new_translation(env, a_translation, *p_translation, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_automatic_translation_save* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_save_automatic_translation(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_translation,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_automatic_translation_save(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_listCardAttachments(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_attachment_summary_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_attachments(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_attachment_summary(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_listAssetTranslations(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_source) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_source) { fail(env, "source is required"); return nullptr; }
  auto* p_source = keep.make<holder_extraction_source>();
  if (!from_java_holder_extraction_source(env, a_source, *p_source, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_translation_reference_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_asset_translations(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_source,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_translation_reference(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_listAssetExtractions(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_asset_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_asset_id = nullptr;
  if (!c_text(env, a_asset_id, keep, p_asset_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_extraction_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_asset_extractions(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_asset_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_extraction(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Extractions_getExtractionOcr(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_ocr_provenance* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_extraction_ocr(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_ocr_provenance(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_ensureHomeProject(JNIEnv* env, jobject, jlong context_handle) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_home_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_ensure_home_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_home_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_importProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_root) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_root = nullptr;
  if (!c_text(env, a_project_root, keep, p_project_root)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_import_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_root,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_listProjects(JNIEnv* env, jobject, jlong context_handle, jstring a_name, jobject a_updated_after, jobject a_updated_before, jobject a_order, jint a_limit, jint a_offset, jboolean a_include_card_counts) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_name = nullptr;
  if (!c_text(env, a_name, keep, p_name)) return nullptr;
  int64_t* p_updated_after = nullptr;
  if (a_updated_after) {
    p_updated_after = keep.make<int64_t>();
    *p_updated_after = unbox_int64(env, a_updated_after);
  }
  int64_t* p_updated_before = nullptr;
  if (a_updated_before) {
    p_updated_before = keep.make<int64_t>();
    *p_updated_before = unbox_int64(env, a_updated_before);
  }
  const holder_list_projects_order p_order = a_order ? static_cast<holder_list_projects_order>(ordinal(env, a_order) + 1) : static_cast<holder_list_projects_order>(0);
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  const bool p_include_card_counts = a_include_card_counts == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_list_item_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_projects(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_name,
      p_updated_after,
      p_updated_before,
      p_order,
      p_limit,
      p_offset,
      p_include_card_counts,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_project_list_item(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_listProjectActivity(JNIEnv* env, jobject, jlong context_handle) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_card_activity_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_project_activity(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_project_card_activity(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_listMissingProjects(JNIEnv* env, jobject, jlong context_handle, jboolean a_removed) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const bool p_removed = a_removed == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_missing_project_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_missing_projects(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_removed,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_missing_project(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_openMissingProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_open_missing_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_removeMissingProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_missing_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_remove_missing_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_missing_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_useProjectAsHome(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_use_project_as_home(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_getProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_createProject(JNIEnv* env, jobject, jlong context_handle, jobject a_project) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_project) { fail(env, "project is required"); return nullptr; }
  auto* p_project = keep.make<holder_new_project>();
  if (!from_java_holder_new_project(env, a_project, *p_project, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_create_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_updateProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_update) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_update) { fail(env, "update is required"); return nullptr; }
  auto* p_update = keep.make<holder_project_update>();
  if (!from_java_holder_project_update(env, a_update, *p_update, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_update_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_update,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_getProjectSettings(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_settings* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_project_settings(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_settings(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_updateProjectSettings(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_update) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_update) { fail(env, "update is required"); return nullptr; }
  auto* p_update = keep.make<holder_project_settings_update>();
  if (!from_java_holder_project_settings_update(env, a_update, *p_update, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_settings* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_update_project_settings(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_update,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_settings(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_deleteProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_delete_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_recordProjectDevice(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_device) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_device) { fail(env, "device is required"); return nullptr; }
  auto* p_device = keep.make<holder_project_device>();
  if (!from_java_holder_project_device(env, a_device, *p_device, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_device* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_record_project_device(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_device,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_device(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Projects_listProjectDevices(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_device_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_project_devices(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_project_device(env, item); });
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Projects_removeProjectDevice(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jlong a_deploy_key_id) {
  if (!context_handle) { fail(env, "context is required"); return ; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return ;
  const int64_t p_deploy_key_id = static_cast<int64_t>(a_deploy_key_id);
  holder_error* error = nullptr;
  const int status = holder_remove_project_device(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_deploy_key_id,
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Maintenance_checkProjectEncryption(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_encryption_check* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_check_project_encryption(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_encryption_check(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Maintenance_repairProjectHierarchy(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_hierarchy_repair_request>();
  if (!from_java_holder_hierarchy_repair_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_hierarchy_repair* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_repair_project_hierarchy(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_hierarchy_repair(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Maintenance_rebuildProject(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_rebuild_request>();
  if (!from_java_holder_rebuild_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_rebuild_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_rebuild_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_rebuild_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Maintenance_reindexSearch(JNIEnv* env, jobject, jlong context_handle) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_reindex_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_reindex_search(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_reindex_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_readRecoverySnapshot(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_cursor, jint a_limit) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_recovery_snapshot_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_read_recovery_snapshot(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_cursor,
      p_limit,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_recovery_snapshot_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_restoreRecoverySnapshot(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_recovery_snapshot_restore>();
  if (!from_java_holder_recovery_snapshot_restore(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_recovery_snapshot(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_restoreBackup(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_backup_restore>();
  if (!from_java_holder_backup_restore(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_restored_backup* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_backup(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_restored_backup(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_restoreRecoveryBundle(JNIEnv* env, jobject, jlong context_handle, jobject a_request, jstring a_asset_directory) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_recovery_snapshot_restore>();
  if (!from_java_holder_recovery_snapshot_restore(env, a_request, *p_request, keep)) return nullptr;
  const char* p_asset_directory = nullptr;
  if (!c_text(env, a_asset_directory, keep, p_asset_directory)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_recovery_bundle(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      p_asset_directory,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_restoreRecoverySnapshotFile(JNIEnv* env, jobject, jlong context_handle, jstring a_snapshot_path, jstring a_project_name, jstring a_asset_directory) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_snapshot_path = nullptr;
  if (!c_text(env, a_snapshot_path, keep, p_snapshot_path)) return nullptr;
  const char* p_project_name = nullptr;
  if (!c_text(env, a_project_name, keep, p_project_name)) return nullptr;
  const char* p_asset_directory = nullptr;
  if (!c_text(env, a_asset_directory, keep, p_asset_directory)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_recovery_snapshot_file(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_snapshot_path,
      p_project_name,
      p_asset_directory,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_generatePassword(JNIEnv* env, jobject) {
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_generated_password* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_generate_password(
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_generated_password(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_exportProjectRecoveryToken(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_recovery_token_export_request>();
  if (!from_java_holder_recovery_token_export_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_recovery_token_export_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_export_project_recovery_token(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_recovery_token_export_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_importProjectRecoveryToken(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_recovery_token_import_request>();
  if (!from_java_holder_recovery_token_import_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_recovery_token_import_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_import_project_recovery_token(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_recovery_token_import_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Recovery_importRecoveryTokenGlobal(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_recovery_token_import_request>();
  if (!from_java_holder_recovery_token_import_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_recovery_token_global_import_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_import_recovery_token_global(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_recovery_token_global_import_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_readHolderMessage(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_holder_message_read>();
  if (!from_java_holder_holder_message_read(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_holder_message_summary* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_read_holder_message(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_holder_message_summary(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_writeDeviceRequestMessage(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_device_request_message_request>();
  if (!from_java_holder_device_request_message_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_holder_message_file* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_write_device_request_message(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_holder_message_file(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_readDeviceRequestText(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_device_request_text>();
  if (!from_java_holder_device_request_text(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_device_request_reading* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_read_device_request_text(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_device_request_reading(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_writeDeviceRequestIssue(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_device_request>();
  if (!from_java_holder_device_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_device_request_issue_text* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_write_device_request_issue(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_device_request_issue_text(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_checkDeviceRequest(JNIEnv* env, jobject, jobject a_check) {
  Keep keep;
  if (!a_check) { fail(env, "check is required"); return nullptr; }
  auto* p_check = keep.make<holder_device_request_check>();
  if (!from_java_holder_device_request_check(env, a_check, *p_check, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_device_request_verdict* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_check_device_request(
      p_check,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_device_request_verdict(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_readPushPermission(JNIEnv* env, jobject, jstring a_permission) {
  Keep keep;
  const char* p_permission = nullptr;
  if (!c_text(env, a_permission, keep, p_permission)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_push_permission* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_read_push_permission(
      p_permission,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_push_permission(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_describeDeviceKey(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_device_key_description_request>();
  if (!from_java_holder_device_key_description_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_device_key_description* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_describe_device_key(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_device_key_description(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_readDeviceKeyOwners(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_repository_device_keys>();
  if (!from_java_holder_repository_device_keys(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_device_key_owner_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_read_device_key_owners(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_device_key_owner(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Messages_findLeftoverDeviceKeys(JNIEnv* env, jobject, jobject a_request) {
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_leftover_device_key_search>();
  if (!from_java_holder_leftover_device_key_search(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_device_key_owner_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_find_leftover_device_keys(
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_device_key_owner(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_getProjectSyncState(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_sync_state* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_project_sync_state(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_sync_state(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_compareConflictCopy(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_copy_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_copy_id = nullptr;
  if (!c_text(env, a_copy_id, keep, p_copy_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_conflict_comparison* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_compare_conflict_copy(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_copy_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_conflict_comparison(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_resolveConflictCopy(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_copy_id, jobject a_resolution) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_copy_id = nullptr;
  if (!c_text(env, a_copy_id, keep, p_copy_id)) return nullptr;
  if (!a_resolution) { fail(env, "resolution is required"); return nullptr; }
  auto* p_resolution = keep.make<holder_conflict_resolution>();
  if (!from_java_holder_conflict_resolution(env, a_resolution, *p_resolution, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_conflict_resolution_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_resolve_conflict_copy(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_copy_id,
      p_resolution,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_conflict_resolution_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_separateConflictCopy(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_copy_id, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_copy_id = nullptr;
  if (!c_text(env, a_copy_id, keep, p_copy_id)) return nullptr;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_separate_conflict_copy_request>();
  if (!from_java_holder_separate_conflict_copy_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_separate_conflict_copy(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_copy_id,
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_trashConflictCopy(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_copy_id, jobject a_confirmation) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_copy_id = nullptr;
  if (!c_text(env, a_copy_id, keep, p_copy_id)) return nullptr;
  if (!a_confirmation) { fail(env, "confirmation is required"); return nullptr; }
  auto* p_confirmation = keep.make<holder_trash_conflict_copy_request>();
  if (!from_java_holder_trash_conflict_copy_request(env, a_confirmation, *p_confirmation, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_metadata* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_trash_conflict_copy(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_copy_id,
      p_confirmation,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_metadata(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_pullProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_sync_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_pull_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_sync_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_pushProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_options) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_options) { fail(env, "options is required"); return nullptr; }
  auto* p_options = keep.make<holder_push_options>();
  if (!from_java_holder_push_options(env, a_options, *p_options, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_sync_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_push_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_options,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_sync_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_syncProject(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_options) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_options) { fail(env, "options is required"); return nullptr; }
  auto* p_options = keep.make<holder_push_options>();
  if (!from_java_holder_push_options(env, a_options, *p_options, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_sync_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_sync_project(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_options,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_sync_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_syncProjectIfDue(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jint a_push_interval_seconds, jint a_pull_interval_seconds) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const int32_t p_push_interval_seconds = static_cast<int32_t>(a_push_interval_seconds);
  const int32_t p_pull_interval_seconds = static_cast<int32_t>(a_pull_interval_seconds);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_due_sync_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_sync_project_if_due(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_push_interval_seconds,
      p_pull_interval_seconds,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_due_sync_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_clearGitLocks(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_cleared_git_locks* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_clear_git_locks(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_cleared_git_locks(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Git_testProjectRemote(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_remote) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_remote) { fail(env, "remote is required"); return nullptr; }
  auto* p_remote = keep.make<holder_remote_test>();
  if (!from_java_holder_remote_test(env, a_remote, *p_remote, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_remote_test_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_test_project_remote(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_remote,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_remote_test_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_listProjectHistory(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jint a_limit, jstring a_cursor, jobject a_kind) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  const holder_list_project_history_kind p_kind = a_kind ? static_cast<holder_list_project_history_kind>(ordinal(env, a_kind) + 1) : static_cast<holder_list_project_history_kind>(0);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_project_history_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_project_history(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_limit,
      p_cursor,
      p_kind,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_project_history_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_listCardHistory(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_history_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_card_history(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_history_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_compareCardHistory(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_to_oid, jstring a_from_oid, jobject a_mode) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_to_oid = nullptr;
  if (!c_text(env, a_to_oid, keep, p_to_oid)) return nullptr;
  const char* p_from_oid = nullptr;
  if (!c_text(env, a_from_oid, keep, p_from_oid)) return nullptr;
  const holder_compare_card_history_mode p_mode = a_mode ? static_cast<holder_compare_card_history_mode>(ordinal(env, a_mode) + 1) : static_cast<holder_compare_card_history_mode>(0);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_history_comparison* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_compare_card_history(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_to_oid,
      p_from_oid,
      p_mode,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_history_comparison(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_getCardHistorySnapshot(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_oid) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_oid = nullptr;
  if (!c_text(env, a_oid, keep, p_oid)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_history_snapshot* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card_history_snapshot(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_oid,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_history_snapshot(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_restoreCardHistorySnapshot(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_card_id, jstring a_oid) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_card_id = nullptr;
  if (!c_text(env, a_card_id, keep, p_card_id)) return nullptr;
  const char* p_oid = nullptr;
  if (!c_text(env, a_oid, keep, p_oid)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_history_restore_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_card_history_snapshot(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_card_id,
      p_oid,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_history_restore_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_listResourceHistory(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_history_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_resource_history(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource_history_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_getResourceHistorySnapshot(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jstring a_oid) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  const char* p_oid = nullptr;
  if (!c_text(env, a_oid, keep, p_oid)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_history_snapshot* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_resource_history_snapshot(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_oid,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource_history_snapshot(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_History_restoreResourceHistorySnapshot(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jstring a_oid) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  const char* p_oid = nullptr;
  if (!c_text(env, a_oid, keep, p_oid)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_resource_history_restore_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_resource_history_snapshot(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_oid,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_resource_history_restore_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_getMyIdentity(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_my_identity* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_my_identity(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_my_identity(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_setMyIdentity(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_choice) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_choice) { fail(env, "choice is required"); return nullptr; }
  auto* p_choice = keep.make<holder_my_identity_choice>();
  if (!from_java_holder_my_identity_choice(env, a_choice, *p_choice, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_my_identity* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_set_my_identity(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_choice,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_my_identity(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_getMyCommitAuthor(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_preview) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const holder_get_my_commit_author_preview p_preview = a_preview ? static_cast<holder_get_my_commit_author_preview>(ordinal(env, a_preview) + 1) : static_cast<holder_get_my_commit_author_preview>(0);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_my_commit_author* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_my_commit_author(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_preview,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_my_commit_author(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_setMyCommitAuthor(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_choice) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_choice) { fail(env, "choice is required"); return nullptr; }
  auto* p_choice = keep.make<holder_my_commit_author_choice>();
  if (!from_java_holder_my_commit_author_choice(env, a_choice, *p_choice, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_my_commit_author* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_set_my_commit_author(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_choice,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_my_commit_author(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_createIdentity(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_create_identity(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listIdentities(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_name, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_name = nullptr;
  if (!c_text(env, a_name, keep, p_name)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_identities(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_name,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_searchIdentities(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_q, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_q = nullptr;
  if (!c_text(env, a_q, keep, p_q)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity_search_hit_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_identities(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_q,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity_search_hit_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_getIdentityBriefing(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jstring a_since, jstring a_as_of, jstring a_until, jstring a_viewer_id, jint a_limit) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  const char* p_since = nullptr;
  if (!c_text(env, a_since, keep, p_since)) return nullptr;
  const char* p_as_of = nullptr;
  if (!c_text(env, a_as_of, keep, p_as_of)) return nullptr;
  const char* p_until = nullptr;
  if (!c_text(env, a_until, keep, p_until)) return nullptr;
  const char* p_viewer_id = nullptr;
  if (!c_text(env, a_viewer_id, keep, p_viewer_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity_briefing* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_identity_briefing(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_since,
      p_as_of,
      p_until,
      p_viewer_id,
      p_limit,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity_briefing(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_getIdentity(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_identity(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listIdentityBacklinks(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jboolean a_include_deleted) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  const bool p_include_deleted = a_include_deleted == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_link_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_identity_backlinks(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_include_deleted,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_link(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_setPreferredName(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jobject a_choice) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  if (!a_choice) { fail(env, "choice is required"); return nullptr; }
  auto* p_choice = keep.make<holder_preferred_name>();
  if (!from_java_holder_preferred_name(env, a_choice, *p_choice, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_set_preferred_name(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_choice,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_addClaim(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_claim) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_claim) { fail(env, "claim is required"); return nullptr; }
  auto* p_claim = keep.make<holder_new_claim>();
  if (!from_java_holder_new_claim(env, a_claim, *p_claim, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_add_claim(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_claim,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_getClaim(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_claim_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_claim_id = nullptr;
  if (!c_text(env, a_claim_id, keep, p_claim_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_claim(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_claim_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listClaims(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_object_type, jstring a_object_id, jobject a_scope, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const holder_list_claims_object_type p_object_type = a_object_type ? static_cast<holder_list_claims_object_type>(ordinal(env, a_object_type) + 1) : static_cast<holder_list_claims_object_type>(0);
  const char* p_object_id = nullptr;
  if (!c_text(env, a_object_id, keep, p_object_id)) return nullptr;
  const holder_list_claims_scope p_scope = a_scope ? static_cast<holder_list_claims_scope>(ordinal(env, a_scope) + 1) : static_cast<holder_list_claims_scope>(0);
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_claims(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_object_type,
      p_object_id,
      p_scope,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listGitAuthors(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_git_author_observation_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_git_authors(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_git_author_observation_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listGitContributors(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_git_contributor_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_git_contributors(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_git_contributor_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_confirmGitAuthor(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_confirmation) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_confirmation) { fail(env, "confirmation is required"); return nullptr; }
  auto* p_confirmation = keep.make<holder_git_author_confirmation>();
  if (!from_java_holder_git_author_confirmation(env, a_confirmation, *p_confirmation, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_confirm_git_author(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_confirmation,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_applyGitAuthorReview(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_review) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  if (!a_review) { fail(env, "review is required"); return nullptr; }
  auto* p_review = keep.make<holder_git_author_review>();
  if (!from_java_holder_git_author_review(env, a_review, *p_review, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_git_author_review_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_apply_git_author_review(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_review,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_git_author_review_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listGitAuthorClaims(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_git_author_claims(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listContributorAccounts(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jlong a_as_of, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const int64_t p_as_of = static_cast<int64_t>(a_as_of);
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_contributor_accounts(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_as_of,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_resolveGitAuthor(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_name, jstring a_email, jlong a_authored_at) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_name = nullptr;
  if (!c_text(env, a_name, keep, p_name)) return nullptr;
  const char* p_email = nullptr;
  if (!c_text(env, a_email, keep, p_email)) return nullptr;
  const int64_t p_authored_at = static_cast<int64_t>(a_authored_at);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_git_author_resolution* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_resolve_git_author(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_name,
      p_email,
      p_authored_at,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_git_author_resolution(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_proposeIdentityMatch(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jobject a_proposal) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  if (!a_proposal) { fail(env, "proposal is required"); return nullptr; }
  auto* p_proposal = keep.make<holder_identity_match_proposal>();
  if (!from_java_holder_identity_match_proposal(env, a_proposal, *p_proposal, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_propose_identity_match(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_proposal,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_decideIdentityMatch(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_claim_id, jobject a_review) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_claim_id = nullptr;
  if (!c_text(env, a_claim_id, keep, p_claim_id)) return nullptr;
  if (!a_review) { fail(env, "review is required"); return nullptr; }
  auto* p_review = keep.make<holder_identity_match_review>();
  if (!from_java_holder_identity_match_review(env, a_review, *p_review, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_decide_identity_match(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_claim_id,
      p_review,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_getIdentityGroup(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_identity_group* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_identity_group(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_identity_group(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_addResourceAttribution(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jobject a_attribution) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  if (!a_attribution) { fail(env, "attribution is required"); return nullptr; }
  auto* p_attribution = keep.make<holder_new_resource_attribution>();
  if (!from_java_holder_new_resource_attribution(env, a_attribution, *p_attribution, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_add_resource_attribution(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_attribution,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listResourceAttributions(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_resource_id, jobject a_role, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_resource_id = nullptr;
  if (!c_text(env, a_resource_id, keep, p_resource_id)) return nullptr;
  const holder_list_resource_attributions_role p_role = a_role ? static_cast<holder_list_resource_attributions_role>(ordinal(env, a_role) + 1) : static_cast<holder_list_resource_attributions_role>(0);
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_resource_attributions(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_resource_id,
      p_role,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_listIdentityAttributions(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_identity_id, jobject a_role, jint a_limit, jstring a_cursor) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_identity_id = nullptr;
  if (!c_text(env, a_identity_id, keep, p_identity_id)) return nullptr;
  const holder_list_identity_attributions_role p_role = a_role ? static_cast<holder_list_identity_attributions_role>(ordinal(env, a_role) + 1) : static_cast<holder_list_identity_attributions_role>(0);
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const char* p_cursor = nullptr;
  if (!c_text(env, a_cursor, keep, p_cursor)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim_page* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_identity_attributions(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_identity_id,
      p_role,
      p_limit,
      p_cursor,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim_page(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Identities_withdrawClaim(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_claim_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_claim_id = nullptr;
  if (!c_text(env, a_claim_id, keep, p_claim_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_claim* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_withdraw_claim(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_claim_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_claim(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Trash_listTrash(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_type) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_type = nullptr;
  if (!c_text(env, a_type, keep, p_type)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_trash_item_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_trash(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_type,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_trash_item(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Trash_emptyTrash(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_type) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const holder_empty_trash_type p_type = a_type ? static_cast<holder_empty_trash_type>(ordinal(env, a_type) + 1) : static_cast<holder_empty_trash_type>(0);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_trash_empty_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_empty_trash(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_type,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_trash_empty_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Trash_deleteTrashItem(JNIEnv* env, jobject, jlong context_handle, jobject a_type, jstring a_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const holder_delete_trash_item_type p_type = a_type ? static_cast<holder_delete_trash_item_type>(ordinal(env, a_type) + 1) : static_cast<holder_delete_trash_item_type>(0);
  const char* p_id = nullptr;
  if (!c_text(env, a_id, keep, p_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_trash_delete_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_delete_trash_item(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_type,
      p_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_trash_delete_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Trash_deleteProjectTrashItem(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jobject a_type, jstring a_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const holder_delete_project_trash_item_type p_type = a_type ? static_cast<holder_delete_project_trash_item_type>(ordinal(env, a_type) + 1) : static_cast<holder_delete_project_trash_item_type>(0);
  const char* p_id = nullptr;
  if (!c_text(env, a_id, keep, p_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_trash_delete_result* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_delete_project_trash_item(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_type,
      p_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_trash_delete_result(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_searchCards(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_q, jint a_limit, jint a_offset) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_q = nullptr;
  if (!c_text(env, a_q, keep, p_q)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_search_card_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_cards(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_q,
      p_limit,
      p_offset,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_search_card(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_searchAttachmentCards(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_q, jint a_limit, jint a_offset) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_q = nullptr;
  if (!c_text(env, a_q, keep, p_q)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_search_card_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_attachment_cards(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_q,
      p_limit,
      p_offset,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_search_card(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_searchCardsByExactTitle(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_title, jint a_limit, jint a_offset) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_title = nullptr;
  if (!c_text(env, a_title, keep, p_title)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_summary_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_cards_by_exact_title(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_title,
      p_limit,
      p_offset,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_card_summary(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_searchAiMessages(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_q, jint a_limit, jint a_offset) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_q = nullptr;
  if (!c_text(env, a_q, keep, p_q)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_search_message_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_ai_messages(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_q,
      p_limit,
      p_offset,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_search_message(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_searchResources(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_q, jint a_limit, jint a_offset) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_q = nullptr;
  if (!c_text(env, a_q, keep, p_q)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_search_resource_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_resources(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_q,
      p_limit,
      p_offset,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_search_resource(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_searchPdfPages(JNIEnv* env, jobject, jlong context_handle, jstring a_project_id, jstring a_q, jint a_limit, jint a_offset) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_project_id = nullptr;
  if (!c_text(env, a_project_id, keep, p_project_id)) return nullptr;
  const char* p_q = nullptr;
  if (!c_text(env, a_q, keep, p_q)) return nullptr;
  int32_t v_limit = static_cast<int32_t>(a_limit);
  const int32_t* p_limit = &v_limit;
  const int32_t p_offset = static_cast<int32_t>(a_offset);
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_search_pdf_match_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_search_pdf_pages(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_project_id,
      p_q,
      p_limit,
      p_offset,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_search_pdf_match(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_getTermStatistics(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_term_statistics_request>();
  if (!from_java_holder_term_statistics_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_term_statistics* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_term_statistics(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_term_statistics(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_getCardKeyphrases(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_card_keyphrases_request>();
  if (!from_java_holder_card_keyphrases_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_keyphrases* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_get_card_keyphrases(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_keyphrases(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_findSimilarCards(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_similar_cards_request>();
  if (!from_java_holder_similar_cards_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_similar_cards* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_find_similar_cards(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_similar_cards(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Search_suggestCardConnections(JNIEnv* env, jobject, jlong context_handle, jobject a_request) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  if (!a_request) { fail(env, "request is required"); return nullptr; }
  auto* p_request = keep.make<holder_card_connections_request>();
  if (!from_java_holder_card_connections_request(env, a_request, *p_request, keep)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_card_connections* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_suggest_card_connections(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_request,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_card_connections(env, (*out));
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Home_listHomeDevices(JNIEnv* env, jobject, jlong context_handle) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_home_device_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_list_home_devices(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_home_device(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Home_removeHomeDevice(JNIEnv* env, jobject, jlong context_handle, jstring a_device_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_device_id = nullptr;
  if (!c_text(env, a_device_id, keep, p_device_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_home_device_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_remove_home_device(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_device_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_home_device(env, item); });
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Home_restoreHomeDevice(JNIEnv* env, jobject, jlong context_handle, jstring a_device_id) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_device_id = nullptr;
  if (!c_text(env, a_device_id, keep, p_device_id)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_home_device_list* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_restore_home_device(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_device_id,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_list(env, ((*out)).items, ((*out)).count, [&](const auto& item) -> jobject { return to_java_holder_home_device(env, item); });
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Home_nameThisDevice(JNIEnv* env, jobject, jlong context_handle, jstring a_name, jstring a_ssh_key) {
  if (!context_handle) { fail(env, "context is required"); return ; }
  Keep keep;
  const char* p_name = nullptr;
  if (!c_text(env, a_name, keep, p_name)) return ;
  const char* p_ssh_key = nullptr;
  if (!c_text(env, a_ssh_key, keep, p_ssh_key)) return ;
  holder_error* error = nullptr;
  const int status = holder_name_this_device(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_name,
      p_ssh_key,
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Home_readHomeCode(JNIEnv* env, jobject, jlong context_handle, jstring a_code) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const char* p_code = nullptr;
  if (!c_text(env, a_code, keep, p_code)) return nullptr;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_home_to_join* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_read_home_code(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_code,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_home_to_join(env, (*out));
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Home_askToJoinHome(JNIEnv* env, jobject, jlong context_handle, jstring a_code, jstring a_device_name) {
  if (!context_handle) { fail(env, "context is required"); return ; }
  Keep keep;
  const char* p_code = nullptr;
  if (!c_text(env, a_code, keep, p_code)) return ;
  const char* p_device_name = nullptr;
  if (!c_text(env, a_device_name, keep, p_device_name)) return ;
  holder_error* error = nullptr;
  const int status = holder_ask_to_join_home(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_code,
      p_device_name,
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}

extern "C" JNIEXPORT jobject JNICALL
Java_team_holder_android_contract_Home_checkJoiningHome(JNIEnv* env, jobject, jlong context_handle, jboolean a_confirmed) {
  if (!context_handle) { fail(env, "context is required"); return nullptr; }
  Keep keep;
  const bool p_confirmed = a_confirmed == JNI_TRUE;
  Arena arena;
  if (!arena.value) { throw_class(env, "team/holder/android/contract/AllocationFailureException", "cannot allocate a result arena"); return nullptr; }
  const holder_home_join_progress* out = nullptr;
  holder_error* error = nullptr;
  const int status = holder_check_joining_home(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      p_confirmed,
      arena.value, &out, &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return nullptr; }
  return to_java_holder_home_join_progress(env, (*out));
}

extern "C" JNIEXPORT void JNICALL
Java_team_holder_android_contract_Home_stopJoiningHome(JNIEnv* env, jobject, jlong context_handle) {
  if (!context_handle) { fail(env, "context is required"); return ; }
  Keep keep;
  holder_error* error = nullptr;
  const int status = holder_stop_joining_home(reinterpret_cast<holder_context*>(static_cast<intptr_t>(context_handle)),
      &error);
  if (status != HOLDER_OK) { throw_status(env, status, error); return ; }
}
