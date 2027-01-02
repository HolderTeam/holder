namespace HolderLinux {

// One local-model dropdown's choices: index 0 is "Automatic", then one entry per installed model,
// then a "Missing:" entry when the saved preference no longer matches any runner's model.
public class AiModelOptions : Object {
    private Gee.ArrayList<string> option_labels = new Gee.ArrayList<string>();
    private Gee.ArrayList<string?> option_values = new Gee.ArrayList<string?>();

    public uint selected_index { get; private set; default = 0; }

    public Gee.ArrayList<string> labels {
        get { return option_labels; }
    }

    public bool has_choices {
        get { return option_values.size > 1; }
    }

    internal void add(string label, string? value) {
        option_labels.add(label);
        option_values.add(value);
    }

    internal void select_last() {
        selected_index = option_values.size - 1;
    }

    // The model ref behind a dropdown position; null for "Automatic" or anything out of range.
    public string? value_at(uint index) {
        if (index == 0 || index >= option_values.size) {
            return null;
        }
        return option_values[(int) index];
    }
}

// Text and decisions for choosing models in Preferences → Assistant.
public class AiConfigPresenter { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public const int LOCAL_MODEL_SAVE_DELAY_MS = 500;

    public static string model_ref(string runner_id, string model_name) {
        return "%s::%s".printf(runner_id, model_name);
    }

    public static string runner_model_label(AiRunnerInfo runner, string model_name) {
        var runner_label = runner.name.strip();
        if (runner_label.length == 0) {
            runner_label = runner.runner_id;
        }
        return "%s / %s".printf(runner_label, model_name);
    }

    public static string model_ref_label(string ref_text, Gee.ArrayList<AiRunnerInfo> runners) {
        var separator = ref_text.index_of("::");
        if (separator < 0) {
            return ref_text;
        }
        var runner_id = ref_text.substring(0, separator);
        var model_name = ref_text.substring(separator + 2);
        foreach (var runner in runners) {
            if (runner.runner_id == runner_id) {
                return runner_model_label(runner, model_name);
            }
        }
        return "%s / %s".printf(runner_id, model_name);
    }

    public static AiModelOptions build_model_options(Gee.ArrayList<AiRunnerInfo> runners,
                                                     string? selected_model) {
        var options = new AiModelOptions();
        options.add("Automatic", null);
        foreach (var runner in runners) {
            for (int i = 0; i < runner.runtime.models.size; i++) {
                var model_name = runner.runtime.models[i];
                var ref_text = model_ref(runner.runner_id, model_name);
                options.add(runner_model_label(runner, model_name), ref_text);
                if (selected_model != null && selected_model == ref_text) {
                    options.select_last();
                }
            }
        }
        if (selected_model != null && options.selected_index == 0) {
            options.add("Missing: %s".printf(model_ref_label(selected_model, runners)), selected_model);
            options.select_last();
        }
        return options;
    }

    public static bool models_match(string? a, string? b) {
        if (a == null && b == null) {
            return true;
        }
        if (a == null || b == null) {
            return false;
        }
        return a == b;
    }

    // Whether a change of the three dropdowns needs a save scheduled: skip when nothing differs
    // from the stored preference, or when the very same selection is already being saved.
    public static bool local_model_save_needed(AiLocalModelConfigInfo stored,
                                               string? fast_model,
                                               string? strong_model,
                                               string? deep_model,
                                               bool save_in_flight,
                                               string? pending_fast,
                                               string? pending_strong,
                                               string? pending_deep) {
        if (models_match(stored.fast_model, fast_model)
            && models_match(stored.strong_model, strong_model)
            && models_match(stored.deep_model, deep_model)) {
            return false;
        }
        if (save_in_flight
            && models_match(pending_fast, fast_model)
            && models_match(pending_strong, strong_model)
            && models_match(pending_deep, deep_model)) {
            return false;
        }
        return true;
    }
}

}
