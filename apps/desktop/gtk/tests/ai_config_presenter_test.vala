using GLib;

namespace HolderLinuxTests {

private string join_parts(string separator, Gee.List<string> parts) {
    var joined = new StringBuilder();
    bool first = true;
    foreach (var part in parts) {
        if (!first) {
            joined.append(separator);
        }
        joined.append(part);
        first = false;
    }
    return joined.str;
}

// ---- Verbatim copies of the logic ai_panel/config.vala used to carry inline ----

private string original_runner_model_label(HolderLinux.AiRunnerInfo runner, string model_name) {
    var runner_label = runner.name.strip();
    if (runner_label.length == 0) {
        runner_label = runner.runner_id;
    }
    return "%s / %s".printf(runner_label, model_name);
}

private string original_model_ref_label(string model_ref, Gee.ArrayList<HolderLinux.AiRunnerInfo> runners_cache) {
    var separator = model_ref.index_of("::");
    if (separator < 0) {
        return model_ref;
    }
    var runner_id = model_ref.substring(0, separator);
    var model_name = model_ref.substring(separator + 2);
    foreach (var runner in runners_cache) {
        if (runner.runner_id == runner_id) {
            return original_runner_model_label(runner, model_name);
        }
    }
    return "%s / %s".printf(runner_id, model_name);
}

// populate_local_model_dropdown(): note the values list is shared by all three dropdowns.
private void original_populate(Gee.ArrayList<HolderLinux.AiRunnerInfo> runners_cache,
                               string? selected_model,
                               Gee.ArrayList<string?> local_model_option_values,
                               Gee.ArrayList<string> labels,
                               out uint selected_index,
                               out bool sensitive) {
    labels.clear();
    local_model_option_values.clear();

    labels.add("Automatic");
    local_model_option_values.add(null);
    selected_index = 0;
    foreach (var runner in runners_cache) {
        for (int i = 0; i < runner.runtime.models.size; i++) {
            var model_name = runner.runtime.models[i];
            var model_ref = "%s::%s".printf(runner.runner_id, model_name);
            labels.add(original_runner_model_label(runner, model_name));
            local_model_option_values.add(model_ref);
            if (selected_model != null && selected_model == model_ref) {
                selected_index = local_model_option_values.size - 1;
            }
        }
    }
    if (selected_model != null && selected_index == 0) {
        labels.add("Missing: %s".printf(original_model_ref_label(selected_model, runners_cache)));
        local_model_option_values.add(selected_model);
        selected_index = local_model_option_values.size - 1;
    }
    sensitive = local_model_option_values.size > 1;
}

private string? original_selected_model(Gee.ArrayList<string?> local_model_option_values, uint selected) {
    if (selected == 0 || selected >= local_model_option_values.size) {
        return null;
    }
    return local_model_option_values[(int) selected];
}

private bool original_models_match(string? a, string? b) {
    if (a == null && b == null) {
        return true;
    }
    if (a == null || b == null) {
        return false;
    }
    return a == b;
}

// The two early returns of schedule_local_model_save() that depend on selection state.
private bool original_save_needed(HolderLinux.AiLocalModelConfigInfo local_model_config,
                                  string? fast_model, string? strong_model, string? deep_model,
                                  bool in_flight, string? pf, string? ps, string? pd) {
    if (original_models_match(local_model_config.fast_model, fast_model) &&
        original_models_match(local_model_config.strong_model, strong_model) &&
        original_models_match(local_model_config.deep_model, deep_model)) {
        return false;
    }
    if (in_flight &&
        original_models_match(pf, fast_model) &&
        original_models_match(ps, strong_model) &&
        original_models_match(pd, deep_model)) {
        return false;
    }
    return true;
}

// ---- Fixtures ----

private HolderLinux.AiRunnerPullInfo make_pull(string runner_id, string model, string status, double percent) {
    return new HolderLinux.AiRunnerPullInfo("job", runner_id, model, status, percent, "download");
}

private Gee.ArrayList<string> strings(string a = "", string b = "", string c = "") {
    var list = new Gee.ArrayList<string>();
    if (a != "") list.add(a);
    if (b != "") list.add(b);
    if (c != "") list.add(c);
    return list;
}

private HolderLinux.AiRunnerInfo make_runner(string runner_id, string name, Gee.ArrayList<string> models,
                                             string? base_url = "http://host:11434", string source = "manual",
                                             bool enabled = true, bool available = true, string version = "0.5",
                                             string error = "",
                                             Gee.ArrayList<HolderLinux.AiRunnerPullInfo>? pulls = null) {
    return new HolderLinux.AiRunnerInfo(
        runner_id, name, "ollama", base_url, source, enabled, 1, 2,
        new HolderLinux.AiRunnerRuntimeInfo(
            true, available, false, 3, version, error, models,
            pulls ?? new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
        )
    );
}

private Gee.ArrayList<HolderLinux.AiRunnerInfo> fixture_runners() {
    var runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    runners.add(make_runner("r1", "Workstation", strings("llama3", "qwen")));
    runners.add(make_runner("r2", "   ", strings("phi")));
    runners.add(make_runner("r3", "Empty", new Gee.ArrayList<string>()));
    return runners;
}

// ---- Tests ----

private void test_label_helpers_match_the_original() {
    var runners = fixture_runners();
    assert(HolderLinux.AiConfigPresenter.model_ref("r1", "llama3") == "r1::llama3");
    assert(HolderLinux.AiConfigPresenter.runner_model_label(runners[0], "llama3") == "Workstation / llama3");
    assert(HolderLinux.AiConfigPresenter.runner_model_label(runners[1], "phi") == "r2 / phi");

    string[] refs = { "r1::llama3", "r2::phi", "gone::x", "no-separator", "r1::", "::model", "a::b::c" };
    for (int i = 0; i < refs.length; i++) {
        assert(HolderLinux.AiConfigPresenter.model_ref_label(refs[i], runners)
               == original_model_ref_label(refs[i], runners));
    }
    assert(HolderLinux.AiConfigPresenter.model_ref_label("gone::x", runners) == "gone / x");
    assert(HolderLinux.AiConfigPresenter.model_ref_label("no-separator", runners) == "no-separator");
}

private void test_model_options_match_the_original_populate() {
    var runners = fixture_runners();
    string?[] selections = { null, "r1::llama3", "r1::qwen", "r2::phi", "gone::x", "r2::nope", "bare" };
    for (int i = 0; i < selections.length; i++) {
        var shared = new Gee.ArrayList<string?>();
        var labels = new Gee.ArrayList<string>();
        uint expected_index;
        bool expected_sensitive;
        original_populate(runners, selections[i], shared, labels, out expected_index, out expected_sensitive);

        var options = HolderLinux.AiConfigPresenter.build_model_options(runners, selections[i]);
        assert(options.labels.size == labels.size);
        for (int l = 0; l < labels.size; l++) {
            assert(options.labels[l] == labels[l]);
        }
        assert(options.selected_index == expected_index);
        assert(options.has_choices == expected_sensitive);
        for (uint p = 0; p < labels.size + 2; p++) {
            assert(options.value_at(p) == original_selected_model(shared, p));
        }
    }

    // No runners and nothing saved: only "Automatic", insensitive.
    var empty = HolderLinux.AiConfigPresenter.build_model_options(new Gee.ArrayList<HolderLinux.AiRunnerInfo>(), null);
    assert(empty.labels.size == 1);
    assert(!empty.has_choices);
    assert(empty.value_at(0) == null);
    // A saved preference with no runners still offers its "Missing:" entry.
    var missing_only = HolderLinux.AiConfigPresenter.build_model_options(new Gee.ArrayList<HolderLinux.AiRunnerInfo>(), "gone::x");
    assert(missing_only.labels[1] == "Missing: gone / x");
    assert(missing_only.selected_index == 1);
    assert(missing_only.has_choices);
}

// The original kept ONE values list for all three dropdowns and rebuilt it per dropdown, so it only
// ever described the last (deep) one. A "Missing:" entry on the fast or strong dropdown therefore
// resolved to null, and a save silently reset that preference to (auto).
private void test_a_missing_model_on_an_earlier_dropdown_is_kept() {
    var runners = fixture_runners();
    var shared = new Gee.ArrayList<string?>();
    var labels = new Gee.ArrayList<string>();
    uint fast_index, strong_index, deep_index;
    bool sensitive;
    original_populate(runners, "gone::x", shared, labels, out fast_index, out sensitive);
    original_populate(runners, null, shared, labels, out strong_index, out sensitive);
    original_populate(runners, null, shared, labels, out deep_index, out sensitive);

    // Original behaviour: the fast dropdown shows "Missing: ..." but its value is lost.
    assert(fast_index == 4);
    assert(original_selected_model(shared, fast_index) == null);

    var fast = HolderLinux.AiConfigPresenter.build_model_options(runners, "gone::x");
    assert(fast.selected_index == 4);
    assert(fast.value_at(fast.selected_index) == "gone::x");

    // Two different missing preferences no longer resolve to each other's value.
    var strong = HolderLinux.AiConfigPresenter.build_model_options(runners, "other::y");
    assert(strong.value_at(strong.selected_index) == "other::y");
    assert(fast.value_at(fast.selected_index) == "gone::x");
}

private void test_save_decision_matches_the_original_for_every_combination() {
    string?[] domain = { null, "a", "b" };
    int compared = 0;
    for (int s1 = 0; s1 < 3; s1++) for (int s2 = 0; s2 < 3; s2++) for (int s3 = 0; s3 < 3; s3++) {
        var stored = new HolderLinux.AiLocalModelConfigInfo(domain[s1], domain[s2], domain[s3], 0);
        for (int f = 0; f < 3; f++) for (int g = 0; g < 3; g++) for (int h = 0; h < 3; h++) {
            for (int flight = 0; flight < 2; flight++) {
                for (int p1 = 0; p1 < 3; p1++) for (int p2 = 0; p2 < 3; p2++) for (int p3 = 0; p3 < 3; p3++) {
                    assert(
                        HolderLinux.AiConfigPresenter.local_model_save_needed(
                            stored, domain[f], domain[g], domain[h], flight == 1, domain[p1], domain[p2], domain[p3]
                        ) == original_save_needed(
                            stored, domain[f], domain[g], domain[h], flight == 1, domain[p1], domain[p2], domain[p3]
                        )
                    );
                    compared++;
                }
            }
        }
    }
    assert(compared == 27 * 27 * 2 * 27);
    assert(HolderLinux.AiConfigPresenter.models_match(null, null));
    assert(!HolderLinux.AiConfigPresenter.models_match(null, "a"));
    assert(!HolderLinux.AiConfigPresenter.models_match("a", null));
    assert(HolderLinux.AiConfigPresenter.models_match("a", "a"));
    assert(HolderLinux.AiConfigPresenter.LOCAL_MODEL_SAVE_DELAY_MS == 500);
}

private void test_drafts_trim_and_validate() {
    var good = new HolderLinux.AiRunnerDraft("  Lab  ", "  http://lab:11434 ");
    assert(good.valid);
    assert(good.name == "Lab");
    assert(good.base_url == "http://lab:11434");
    assert(good.error_message == null);

    string[] blanks = { "", "   ", "\t\n" };
    for (int i = 0; i < blanks.length; i++) {
        var no_name = new HolderLinux.AiRunnerDraft(blanks[i], "http://x");
        var no_url = new HolderLinux.AiRunnerDraft("Lab", blanks[i]);
        assert(!no_name.valid && !no_url.valid);
        assert(no_name.error_message == "Give it a name and an address.");
        assert(no_url.error_message == HolderLinux.AiRunnerDraft.REQUIRED_MESSAGE);
    }

    var key = new HolderLinux.AiProviderKeyDraft("  sk-secret \n");
    assert(key.valid);
    assert(key.key == "sk-secret");
    assert(key.error_message == null);
    for (int i = 0; i < blanks.length; i++) {
        var empty = new HolderLinux.AiProviderKeyDraft(blanks[i]);
        assert(!empty.valid);
        assert(empty.error_message == "Paste the key first.");
    }
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/ai-config-presenter/labels", test_label_helpers_match_the_original);
    Test.add_func("/holder/ai-config-presenter/model-options", test_model_options_match_the_original_populate);
    Test.add_func("/holder/ai-config-presenter/missing-model-on-earlier-dropdown",
                  test_a_missing_model_on_an_earlier_dropdown_is_kept);
    Test.add_func("/holder/ai-config-presenter/save-decision", test_save_decision_matches_the_original_for_every_combination);
    Test.add_func("/holder/ai-config-presenter/drafts", test_drafts_trim_and_validate);
    return Test.run();
}

}
