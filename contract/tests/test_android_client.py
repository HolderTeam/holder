"""The generic Android client: every core operation, from type rules alone."""

from copy import deepcopy
from pathlib import Path

import pytest
from test_generate import with_record_results

from compiler.ir import ContractView
from generators.android.client import JNI_PATH, KOTLIN_DIR, generate_android_client
from generators.common import Unsupported
from test_support.contract import extract

CONTRACT = Path(__file__).resolve().parents[1]


def holder_ir():
    return extract(CONTRACT, "interface")


def client(ir):
    return generate_android_client(ContractView.model_validate(ir))


def test_every_core_operation_has_a_kotlin_function_and_a_jni_entry_point():
    ir = holder_ir()
    files = client(ir)
    kotlin = "\n".join(text for path, text in files.items() if path.endswith(".kt"))
    for op in ir["operations"]:
        if op["daemon_only"] or op.get("error"):
            continue
        name = op["name"].split("_")[0] + "".join(part.title() for part in op["name"].split("_")[1:])
        assert f"external fun {name}(" in kotlin, op["name"]
        jni = "\n".join(text for path, text in files.items() if path.endswith(".cpp"))
        assert f"_{name}(" in jni, op["name"]


def test_host_provider_has_generated_callbacks_and_thread_attachment():
    files = client(holder_ir())
    kotlin = files[f"{KOTLIN_DIR}/TimeZoneProvider.kt"]
    jni = files["apps/mobile/android/app/src/main/cpp/generated/time_zone_provider_host.cpp"]
    assert "fun utcOffset(zone: String, utcSeconds: Long): Long?" in kotlin
    assert "fun currentZone(): String" in kotlin
    assert "AttachCurrentThread" in jni and "DetachCurrentThread" in jni
    assert "holder_register_time_zone_provider(&callbacks, ctx, destroy, &error)" in jni
    keyring = files["apps/mobile/android/app/src/main/cpp/generated/keyring_provider_host.cpp"]
    assert "holder_register_keyring_provider(&callbacks, ctx, &keyring_destroy, &error)" in keyring
    assert "AttachCurrentThread" in keyring and "DetachCurrentThread" in keyring
    assert "fun lookup(kind: Int, service: String, account: String, projectId: String?): String?" in \
        files[f"{KOTLIN_DIR}/KeyringProvider.kt"]
    signer = files["apps/mobile/android/app/src/main/cpp/generated/ssh_signer_host.cpp"]
    assert "holder_register_ssh_signer(" in signer
    assert "AttachCurrentThread" in signer and "DetachCurrentThread" in signer
    assert "fun sign(data: ByteArray): ByteArray" in files[f"{KOTLIN_DIR}/SshSigner.kt"]
    sign_in = files["apps/mobile/android/app/src/main/cpp/generated/git_sign_in_host.cpp"]
    assert "holder_register_git_sign_in(&callbacks, ctx, destroy, &error)" in sign_in
    assert "AttachCurrentThread" in sign_in and "DetachCurrentThread" in sign_in
    assert "fun accessToken(): String?" in files[f"{KOTLIN_DIR}/GitSignIn.kt"]
    storage = files["apps/mobile/android/app/src/main/cpp/generated/storage_provider_host.cpp"]
    assert "holder_register_storage_provider(c_kind, &callbacks, ctx, destroy, &error)" in storage
    assert "AttachCurrentThread" in storage and "DetachCurrentThread" in storage
    assert "HOLDER_STORAGE_ERROR_UNAVAILABLE" in storage
    assert "fun exists(objectKey: String): Boolean" in files[f"{KOTLIN_DIR}/StorageProvider.kt"]


def test_android_rejects_host_shape_it_cannot_lower():
    ir = holder_ir()
    keyring = next(interface for interface in ir["interfaces"] if interface["name"] == "KeyringProvider")
    lookup = next(method for method in keyring["methods"] if method["name"] == "lookup")
    lookup["returns"] = {"kind": "int64"}
    with pytest.raises(Unsupported, match="KeyringProvider.lookup: int64 host callback results"):
        client(ir)


def test_android_rejects_unsupported_storage_callback_shape():
    ir = holder_ir()
    storage = next(interface for interface in ir["interfaces"] if interface["name"] == "StorageProvider")
    exists = next(method for method in storage["methods"] if method["name"] == "exists")
    exists["returns"] = {"kind": "int32"}
    with pytest.raises(Unsupported, match="StorageProvider.exists: int32 host callback results"):
        client(ir)


def test_android_refuses_record_results_until_it_lowers_them():
    with pytest.raises(Unsupported, match="Android host adapter does not support TextSegmenter"):
        client(with_record_results(holder_ir()))


def test_a_new_operation_needs_no_generator_change():
    ir = holder_ir()
    get_card = next(op for op in ir["operations"] if op["name"] == "get_card")
    ir["operations"].append({**deepcopy(get_card), "name": "get_card_again"})
    files = client(ir)
    assert "external fun getCardAgain(" in files[f"{KOTLIN_DIR}/Cards.kt"]
    assert "Java_team_holder_android_contract_Cards_getCardAgain(" in files[JNI_PATH]
    assert "holder_get_card_again(" in files[JNI_PATH]


def test_a_new_enum_choice_reaches_kotlin_and_jni():
    ir = holder_ir()
    move = next(r for r in ir["records"] if r["name"] == "CardMove")
    intent = next(f for f in move["fields"] if f["name"] == "intent")
    intent["type"]["values"].append("to_middle")
    files = client(ir)
    assert 'TO_MIDDLE("to_middle")' in files[f"{KOTLIN_DIR}/Cards.kt"]


def test_error_kinds_become_exceptions_with_their_codes():
    files = client(holder_ir())
    assert "class NotFoundException(message: String) : ContractException(4040, message)" in files[f"{KOTLIN_DIR}/Errors.kt"]
    assert "class InvalidMoveException(message: String) : ContractException(4220, message)" in files[f"{KOTLIN_DIR}/Cards.kt"]
    assert 'case 4040: type = "team/holder/android/contract/NotFoundException"; break;' in files[JNI_PATH]


def test_runtime_operations_follow_their_context_modes():
    files = client(holder_ir())
    runtime = files[f"{KOTLIN_DIR}/Runtime.kt"]
    jni = files[JNI_PATH]
    assert "external fun version(): CoreVersion" in runtime
    assert "external fun contextOpen(\n        dataDir: String,\n        schemaSql: String? = null,\n    ): Long" in runtime
    assert "external fun contextDestroy(\n        contextHandle: Long,\n    )" in runtime
    assert "external fun databaseRebuild(\n        dataDir: String," in runtime
    assert "Runtime_contextOpen(JNIEnv* env, jobject, jstring a_data_dir" in jni
    assert "holder_context_open(\n      p_data_dir,\n      p_schema_sql,\n      &opened, &error);" in jni
    assert "Runtime_contextDestroy(JNIEnv*, jobject, jlong context_handle)" in jni
    assert "holder_database_rebuild(\n      p_data_dir," in jni


def test_error_operations_stay_out_of_the_kotlin_client():
    files = client(holder_ir())
    kotlin = "\n".join(text for path, text in files.items() if path.endswith(".kt"))
    assert "fun errorMessage(" not in kotlin and "fun errorDestroy(" not in kotlin
    assert "Runtime_errorMessage" not in files[JNI_PATH]
