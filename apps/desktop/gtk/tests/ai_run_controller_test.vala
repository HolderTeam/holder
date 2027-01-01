using GLib;

namespace HolderLinuxTests {

// "prompt: hello", or "reply (model · provider): hello".
private string message_text(HolderLinux.AiMessageKind kind, string heading, string text) {
    string[] names = { "prompt", "reply", "note" };
    return "%s%s: %s".printf(names[kind], heading.length > 0 ? " (%s)".printf(heading) : "", text);
}

private string transcript_text(HolderLinux.AiTranscript transcript) {
    string[] parts = {};
    foreach (var message in transcript.messages) parts += message_text(message.kind, message.heading, message.text);
    return string.joinv("\n\n", parts);
}

private void test_send_with_existing_thread_streams_and_completes() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.card = new HolderLinux.CardDetail("c1", "p1", "Card", "Body", 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool done = false;
    int send_enabled_events = 0;
    string output_chunks = "";
    controller.status_changed.connect((text) => {
        if (text == "AI run complete") {
            done = true;
        }
    });
    controller.set_send_enabled_requested.connect((enabled) => {
        send_enabled_events++;
    });
    controller.append_output_requested.connect((kind, heading, text) => {
        if (kind == HolderLinux.AiMessageKind.REPLY) output_chunks += text;
    });
    controller.append_output_chunk_requested.connect((text) => {
        output_chunks += text;
    });

    controller.on_send_clicked("hello world");
    assert(wait_for_condition(() => done));
    assert(api.run_calls == 1);
    assert(api.last_thread_id == "t1");
    assert(send_enabled_events >= 2);
    assert(output_chunks.contains("hello"));
}

private void test_send_without_thread_creates_thread_then_runs() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = null;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool done = false;
    controller.status_changed.connect((text) => {
        if (text == "AI run complete") {
            done = true;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => done));
    assert(ctx.create_thread_calls == 1);
    assert(ctx.reload_threads_calls == 2);
    assert(ctx.selected_thread_id == "t-created");
    assert(api.run_calls == 1);
    assert(api.last_thread_id == "t-created");
}

private void test_send_with_selected_runner_and_model_passes_run_options() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool done = false;
    controller.status_changed.connect((text) => {
        if (text == "AI run complete") {
            done = true;
        }
    });

    controller.on_send_clicked("hello world", "manual-a", "qwen3:4b");
    assert(wait_for_condition(() => done));
    assert(api.run_calls == 1);
    assert(api.last_thread_id == "t1");
    assert(api.last_run_runner_id == "manual-a");
    assert(api.last_run_model == "qwen3:4b");
}

private void test_send_requires_project() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = null;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_error = false;
    controller.error_reported.connect((title, details) => {
        if (title == "No project selected") {
            got_error = true;
        }
    });
    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => got_error));
    assert(api.run_calls == 0);
}

private void test_send_requires_prompt() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_error = false;
    controller.error_reported.connect((title, details) => {
        if (title == "Prompt required") {
            got_error = true;
        }
    });

    controller.on_send_clicked("   ");
    assert(wait_for_condition(() => got_error));
    assert(api.run_calls == 0);
}

private void test_start_model_pull_emits_status_and_toast() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_toast = false;
    bool saw_started = false;
    controller.toast_requested.connect((message) => {
        if (message.contains("Started pull")) {
            saw_toast = true;
        }
    });
    controller.status_changed.connect((text) => {
        if (text.contains("Pull job started")) {
            saw_started = true;
        }
    });

    controller.start_model_pull.begin("phi4");
    assert(wait_for_condition(() => saw_toast && saw_started));
    assert(api.start_pull_calls == 1);
    assert(api.last_pull_model == "phi4");
}

private void test_start_model_pull_with_empty_job_id_reports_started() {
    var api = new AiRunFakeApi();
    api.pull_returns_empty_job_id = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_started = false;
    controller.status_changed.connect((text) => {
        if (text == "Pull started: phi4") {
            saw_started = true;
        }
    });

    controller.start_model_pull.begin("phi4");
    assert(wait_for_condition(() => saw_started));
    assert(api.start_pull_calls == 1);
}

private void test_refresh_status_emits_render_status() {
    var api = new AiRunFakeApi();
    var runner_models = new Gee.ArrayList<string>();
    runner_models.add("phi4-mini");
    api.runners.add(
        new HolderLinux.AiRunnerInfo(
            "manual-a",
            "Manual A",
            "ollama",
            "http://127.0.0.1:22434",
            "manual",
            true,
            1,
            1,
            new HolderLinux.AiRunnerRuntimeInfo(
                true,
                true,
                false,
                1,
                "",
                "0.6.0",
                runner_models,
                new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
            )
        )
    );
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool rendered = false;
    controller.render_status_requested.connect((capabilities, status) => {
        rendered = true;
    });

    controller.refresh_status.begin();
    assert(wait_for_condition(() => rendered));
    assert(api.last_capabilities_runner_id == null);
    assert(controller.get_last_rendered_runners().size == 1);
    assert(controller.get_last_rendered_runners()[0].runner_id == "manual-a");
    assert(controller.get_last_rendered_runners()[0].runtime.models.size == 1);
    assert(controller.get_last_rendered_runners()[0].runtime.models[0] == "phi4-mini");
}

private void test_refresh_status_error_preserves_rendered_state_and_emits_status_error() {
    var api = new AiRunFakeApi();
    api.fail_capabilities = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_status = false;
    bool got_error = false;
    bool got_render_reset = false;
    controller.status_changed.connect((text) => {
        if (text == "AI status refresh failed") {
            got_status = true;
        }
    });
    controller.error_reported.connect((title, details) => {
        if (title == "AI status refresh failed" && details.contains("capabilities failed")) {
            got_error = true;
        }
    });
    controller.render_status_error_requested.connect((message) => {
        got_render_reset = true;
    });

    controller.refresh_status.begin();
    assert(wait_for_condition(() => got_status && got_error));
    assert(!got_render_reset);
}

private void test_start_model_pull_error_emits_error() {
    var api = new AiRunFakeApi();
    api.fail_pull = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_error = false;
    controller.error_reported.connect((title, details) => {
        if (title == "Failed to start model pull") {
            got_error = true;
        }
    });

    controller.start_model_pull.begin("phi4");
    assert(wait_for_condition(() => got_error));
}

private void test_stream_progress_fallback_failed_events_are_rendered() {
    var api = new AiRunFakeApi();
    api.emit_progress = true;
    api.emit_fallback = true;
    api.emit_failed = true;
    api.emitted_provider = "ollama";
    api.emitted_model = "phi4";
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_progress = false;
    bool saw_fallback = false;
    bool saw_failed = false;
    controller.append_output_requested.connect((kind, heading, text) => {
        if (text.contains("working (ollama/phi4)")) {
            saw_progress = true;
        }
        if (text.contains("Fallback from ollama/phi4")) {
            saw_fallback = true;
        }
        if (text.contains("bad prompt")) {
            saw_failed = true;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => saw_progress && saw_fallback && saw_failed));
}

private void test_a_failure_that_ends_the_run_is_shown_once() {
    var api = new AiRunFakeApi();
    api.emit_fallback = true;
    api.emit_failed = true;
    api.failed_error = "rate limit";
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "Thread 1", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    string notes = "";
    controller.append_output_requested.connect((kind, heading, text) => {
        if (kind == HolderLinux.AiMessageKind.NOTE) notes += text + "|";
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => ctx.reload_threads_calls == 1));
    assert(notes == "AI run failed: rate limit|");
}

private void test_a_stored_failure_is_shown_with_its_prompt() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m1", "t1", "user", "cloud", null, null, "again", 1, "", "no credit"));
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    var shown = new ShownOutput(controller);

    controller.show_selected_thread();
    assert(wait_for_condition(() => shown.text == "prompt: again\n\nnote: AI run failed: no credit"));

    // While the same question is asked again, the failed one stays.
    string on_return = "";
    api.between_chunks = () => {
        ctx.thread = new HolderLinux.AiThreadSummary("t2", "p1", "Other", 1, 1);
        controller.show_selected_thread();
        ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
        controller.show_selected_thread();
        assert(wait_for_condition(() => shown.text.contains("hello")));
        on_return = shown.text;
        return Source.REMOVE;
    };
    controller.on_send_clicked("again");
    assert(wait_for_condition(() => on_return.length > 0));
    assert(on_return.has_prefix("prompt: again\n\nnote: AI run failed: no credit\n\nprompt: again\n\nreply"));
}

private void test_stream_failed_without_error_uses_default_message() {
    var api = new AiRunFakeApi();
    api.emit_failed_empty = true;
    api.done_without_model = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_default_failed = false;
    bool saw_done_model_message = false;
    controller.append_output_requested.connect((kind, heading, text) => {
        if (text == "AI run failed: Run failed.") {
            saw_default_failed = true;
        }
        if (text.contains("Completed with")) {
            saw_done_model_message = true;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => saw_default_failed));
    assert(!saw_done_model_message);
}

private void test_refresh_selected_thread_output_includes_provider_and_model_labels() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m1", "t1", "assistant", "cloud", "openai", "gpt-5.4", "answer", 1, "length")
    );
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m2", "t1", "user", "local", null, null, "question", 2)
    );
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    string transcript = "";
    controller.replace_output_requested.connect((text) => {
        transcript = transcript_text(text);
    });

    controller.refresh_selected_thread_output.begin();
    assert(wait_for_condition(() => transcript.length > 0));
    assert(transcript.contains("reply (gpt-5.4 · OpenAI): answer"));
    assert(transcript.contains("This reply was cut short: it reached the length limit."));
    assert(transcript.contains("prompt: question"));
}

private void test_a_stored_reply_can_be_copied_to_a_card() {
    var ctx = new AiRunFakeContext();
    ctx.api = new AiRunFakeApi();
    ctx.project = new HolderLinux.Project("p1", "P", "", "plain", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    string[] parts = {"user", "Why is the sky blue?\nBriefly.", "assistant", "Air scatters blue light.",
                      "user", "Again", "assistant", "# The **blue** sky\n\nScattering."};
    for (int i = 0; i < parts.length; i += 2) {
        ctx.transcript_messages.add(new HolderLinux.AiMessage(
            "m%d".printf(i / 2), "t1", parts[i], "local", "LocalRunner", "phi4", parts[i + 1], i
        ));
    }
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    HolderLinux.AiTranscript? shown = null;
    controller.replace_output_requested.connect((transcript) => { shown = transcript; });
    controller.refresh_selected_thread_output.begin();
    assert(wait_for_condition(() => shown != null));
    var messages = ((!) shown).messages;
    assert(messages.size == 4);
    assert(messages[0].message_id == ""); // Only replies can be copied.

    controller.copy_to_card.begin(messages[1]);
    controller.copy_to_card.begin(messages[3]);
    assert(ctx.copied.size == 2);
    assert(ctx.copied[0] == "Why is the sky blue?|# Why is the sky blue?\n\nAir scatters blue light.|m1|phi4 · Local");
    // A reply with a title of its own keeps it.
    assert(ctx.copied[1] == "The blue sky|# The **blue** sky\n\nScattering.|m3|phi4 · Local");

    // Only the marks around bold, italic and code go, not every "*".
    string[] titles = {"2 * 3 = 6", "2 * 3 = 6", "***All* of it** and `a*b*c`", "All of it and a*b*c",
                       "*One* * **two**", "One * two", "5* hotels", "5* hotels",
                       "**A** or **B**?", "A or B?", "Solve *x* + *y* = 5", "Solve x + y = 5",
                       "x ** 2 + y ** 2", "x ** 2 + y ** 2", "**kwargs and **args", "**kwargs and **args",
                       "**Bold *and italic***", "Bold and italic", "2 \\* 3 and *4 \\* 5*", "2 * 3 and 4 * 5",
                       "\\*not bold\\*", "*not bold*", "`a\\*b` in C:\\dir", "a\\*b in C:\\dir"};
    for (int i = 0; i < titles.length; i += 2) {
        controller.copy_to_card.begin(new HolderLinux.AiTranscriptMessage(
            HolderLinux.AiMessageKind.REPLY, "phi4", "# " + titles[i] + "\n\nMore", "m9", "Question"
        ));
        assert(ctx.copied[ctx.copied.size - 1].has_prefix(titles[i + 1] + "|"));
    }
    ctx.copied.clear();

    bool refused = false;
    controller.error_reported.connect((title, details) => { refused = title == "Cannot copy to a card"; });
    ctx.project = new HolderLinux.Project("p2", "Other", "", "plain", 1, 1);
    controller.copy_to_card.begin(messages[1]);
    assert(refused && ctx.copied.size == 0);
}

private void test_a_finished_run_says_why_its_reply_was_cut_short() {
    string[] reasons = { "length", "filtered", "declined", "something new", "" };
    string[] notes = {
        "This reply was cut short: it reached the length limit.",
        "This reply was cut short: the service's content filter stopped it.",
        "The model declined this request.",
        "This reply was cut short: the service stopped before finishing it.",
        ""
    };
    for (int i = 0; i < reasons.length; i++) {
        var controller = new HolderLinux.AiRunController(new AiRunFakeContext(), new TestScheduler());
        string shown = "";
        controller.append_output_requested.connect((kind, heading, text) => shown += text);
        var data = new Json.Object();
        if (reasons[i].length > 0) data.set_string_member("cut_short", reasons[i]);
        controller.handle_ai_run_event("done", data);
        assert(shown == notes[i]);
    }
}

private void test_refresh_selected_thread_output_without_thread_clears_output() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.thread = null;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool replaced = false;
    string transcript = "not-cleared";
    controller.replace_output_requested.connect((text) => {
        replaced = true;
        transcript = transcript_text(text);
    });

    controller.refresh_selected_thread_output.begin();
    assert(wait_for_condition(() => replaced));
    assert(transcript == "");
}

private void test_refresh_selected_thread_output_error_clears_output_and_reports_error() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.fail_list_ai_messages = true;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool replaced = false;
    bool errored = false;
    string transcript = "not-cleared";
    controller.replace_output_requested.connect((text) => {
        replaced = true;
        transcript = transcript_text(text);
    });
    controller.error_reported.connect((title, details) => {
        if (title == "Failed to load AI thread" && details.contains("list ai messages failed")) {
            errored = true;
        }
    });

    controller.refresh_selected_thread_output.begin();
    assert(wait_for_condition(() => replaced && errored));
    assert(transcript == "");
}

private void test_refresh_selected_thread_output_discards_stale_success_result() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.list_ai_messages_delay_ms = 50;
    ctx.delayed_list_ai_messages_calls_remaining = 1;
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m1", "t1", "assistant", "local", null, null, "old", 1)
    );
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    string transcript = "";
    controller.replace_output_requested.connect((text) => {
        transcript = transcript_text(text);
    });

    controller.refresh_selected_thread_output.begin();
    ctx.transcript_messages.clear();
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m2", "t1", "assistant", "local", null, null, "new", 2)
    );
    controller.refresh_selected_thread_output.begin();

    assert(wait_for_condition(() => transcript.contains("new")));
    var stable = transcript;
    assert(wait_for_condition(() => true));
    assert(stable == transcript);
    assert(!transcript.contains("old"));
}

private void test_refresh_selected_thread_output_discards_stale_failure_result() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.list_ai_messages_delay_ms = 50;
    ctx.delayed_list_ai_messages_calls_remaining = 1;
    ctx.fail_list_ai_messages_calls_remaining = 1;
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m2", "t1", "assistant", "local", null, null, "fresh", 2)
    );
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    string transcript = "";
    bool errored = false;
    controller.replace_output_requested.connect((text) => {
        transcript = transcript_text(text);
    });
    controller.error_reported.connect((title, details) => {
        if (title == "Failed to load AI thread") {
            errored = true;
        }
    });

    controller.refresh_selected_thread_output.begin();
    controller.refresh_selected_thread_output.begin();

    assert(wait_for_condition(() => transcript.contains("fresh")));
    assert(!errored);
}

private void test_show_selected_thread_loads_only_a_different_thread() {
    var ctx = new AiRunFakeContext();
    ctx.api = new AiRunFakeApi();
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m1", "t1", "user", "local", null, null, "first", 1)
    );
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    int replacements = 0;
    string transcript = "";
    controller.replace_output_requested.connect((text) => {
        replacements++;
        transcript = transcript_text(text);
    });

    controller.show_selected_thread();
    assert(wait_for_condition(() => transcript.contains("first")));

    var before = replacements;
    controller.show_selected_thread();
    assert(replacements == before);

    ctx.thread = new HolderLinux.AiThreadSummary("t2", "p1", "T2", 1, 1);
    ctx.transcript_messages.clear();
    controller.show_selected_thread();
    assert(wait_for_condition(() => transcript == ""));

    ctx.thread = null;
    before = replacements;
    controller.show_selected_thread();
    assert(replacements > before);
    assert(transcript == "");
}

// Follows the reply box: what it was set to, and what was added since.
private class ShownOutput : Object {
    public string text = "";

    public ShownOutput(HolderLinux.AiRunController controller) {
        controller.replace_output_requested.connect((value) => { text = transcript_text(value); });
        controller.append_output_chunk_requested.connect((value) => { text += value; });
        controller.append_output_requested.connect((kind, heading, value) => {
            if (text.length > 0) text += "\n\n";
            text += message_text(kind, heading, value);
        });
    }
}

private void check_reply_after_switching_threads(bool switch_back) {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var asked = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.thread = asked;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    var shown = new ShownOutput(controller);
    bool finished = false;
    controller.status_changed.connect((text) => { if (text == "AI run complete") finished = true; });

    string on_return = "";
    api.between_chunks = () => {
        ctx.thread = new HolderLinux.AiThreadSummary("t2", "p1", "Other", 1, 1);
        ctx.transcript_messages.clear();
        controller.show_selected_thread();
        assert(wait_for_condition(() => shown.text == ""));
        if (switch_back) {
            // By now the daemon has stored the prompt, but not the reply.
            ctx.thread = asked;
            ctx.transcript_messages.add(
                new HolderLinux.AiMessage("m1", "t1", "user", "local", null, null, "before", 1));
            ctx.transcript_messages.add(
                new HolderLinux.AiMessage("m2", "t1", "user", "local", null, null, "prompt", 2));
            controller.show_selected_thread();
            assert(wait_for_condition(() => shown.text.contains("hello")));
            on_return = shown.text;
        }
        return Source.REMOVE;
    };

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => finished));
    if (switch_back) {
        assert(on_return == "prompt: before\n\nprompt: prompt\n\nreply (phi4): hello");
        assert(ctx.thread.thread_id == "t1");
    } else {
        // Neither the reply nor the end of the run disturbs the other conversation.
        assert(shown.text == "");
        assert(ctx.thread.thread_id == "t2");
        assert(ctx.reload_threads_calls == 1);
    }
}

private void test_a_failed_send_keeps_a_conversation_that_is_still_loading() {
    var api = new AiRunFakeApi();
    api.fail_stream = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.list_ai_messages_delay_ms = 50;
    ctx.delayed_list_ai_messages_calls_remaining = 1;
    // The new prompt repeats an answered one, which has to stay.
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m1", "t1", "user", "local", null, null, "again", 1));
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m2", "t1", "assistant", "local", null, null, "answer", 2));
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    var shown = new ShownOutput(controller);
    controller.show_selected_thread();
    controller.on_send_clicked("again");
    assert(wait_for_condition(() => shown.text.contains("answer")));
    assert(shown.text == "prompt: again\n\nreply (Assistant): answer\n\n" +
           "prompt: again\n\nnote: AI run failed: stream failed");
}

private void test_a_reply_stays_out_of_another_thread() {
    check_reply_after_switching_threads(false);
}

private void test_a_running_reply_is_shown_again_on_return() {
    check_reply_after_switching_threads(true);
}

private void test_refresh_selected_thread_output_covers_system_default_and_provider_only_headings() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m1", "t1", "system", "local", null, null, "system note", 1)
    );
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m2", "t1", "tool", "local", null, null, "tool note", 2)
    );
    ctx.transcript_messages.add(
        new HolderLinux.AiMessage("m3", "t1", "assistant", "cloud", "openai", null, "provider only", 3)
    );
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    string transcript = "";
    controller.replace_output_requested.connect((text) => {
        transcript = transcript_text(text);
    });

    controller.refresh_selected_thread_output.begin();
    assert(wait_for_condition(() => transcript.length > 0));
    assert(transcript.contains("note: system note"));
    assert(transcript.contains("note (tool): tool note"));
    assert(transcript.contains("reply (OpenAI): provider only"));
}

private void test_handle_ai_run_event_formats_runner_targets_without_provider() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    var outputs = new Gee.ArrayList<string>();
    controller.append_output_requested.connect((kind, heading, text) => {
        outputs.add(text);
    });

    var runner_model = new Json.Object();
    runner_model.set_string_member("message", "working");
    runner_model.set_string_member("runner_id", "manual-a");
    runner_model.set_string_member("model", "phi4");
    controller.handle_ai_run_event("progress", runner_model);

    var runner_only = new Json.Object();
    runner_only.set_string_member("message", "working");
    runner_only.set_string_member("runner_id", "manual-a");
    controller.handle_ai_run_event("progress", runner_only);

    assert(outputs.size == 2);
    assert(outputs[0] == "working (manual-a/phi4)");
    assert(outputs[1] == "working (manual-a)");
}

private void test_run_activity_details_capture_stream_metadata() {
    var api = new AiRunFakeApi();
    api.emit_router_result = true;
    api.emitted_provider = "openai";
    api.emitted_model = "gpt-5.4";
    api.emitted_router_model = "qwen3:4b";
    api.emitted_run_id = "run-42";
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    HolderLinux.AiRunDetails? start_details = null;
    HolderLinux.AiRunDetails? complete_details = null;
    controller.activity_requested.connect((kind, message, project_id, card_id, details) => {
        var ai_details = details as HolderLinux.AiRunDetails;
        if (kind == "action.ai.run.start") {
            start_details = ai_details;
        } else if (kind == "result.ai.run_complete") {
            complete_details = ai_details;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => complete_details != null));
    assert(start_details != null);
    assert(((!) start_details).thread_id == "t1");
    assert(((!) start_details).prompt_chars == "prompt".length);
    assert(((!) start_details).run_id == "");
    assert(!((!) start_details).success);

    assert(((!) complete_details).thread_id == "t1");
    assert(((!) complete_details).run_id == "run-42");
    assert(((!) complete_details).provider == "openai");
    assert(((!) complete_details).model == "gpt-5.4");
    assert(((!) complete_details).router_model == "qwen3:4b");
    assert(((!) complete_details).prompt_chars == "prompt".length);
    assert(((!) complete_details).success);
}

private void test_create_thread_from_prompt_without_project_errors() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = null;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_error = false;
    controller.error_reported.connect((title, details) => {
        if (title == "Cannot create thread") {
            got_error = true;
        }
    });

    controller.create_thread_from_prompt.begin();
    assert(wait_for_condition(() => got_error));
}

private void test_set_panel_visible_starts_and_stops_polling() {
    var api = new AiRunFakeApi();
    api.status_active_pull_jobs = 1;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    controller.set_panel_visible(true);
    assert(wait_for_condition(() => scheduler.repeating_scheduled > 0));
    controller.set_panel_visible(false);
    assert(scheduler.cancel_calls > 0);
}

private class RetryApi : AiRunFakeApi, HolderLinux.IAiRunnerRetryApi {
    public string retried = "";
    public string wakes = "";

    public RetryApi() {
        add("here", true, false);
        add("asleep", true, false);
        add("off", false, false);
        add("awake", true, true);
    }

    private void add(string id, bool enabled, bool available) {
        var none = new Gee.ArrayList<string>();
        runners.add(new HolderLinux.AiRunnerInfo(
            id, id, "ollama", "", "manual", enabled, 0, 0,
            new HolderLinux.AiRunnerRuntimeInfo(true, available, false, 0, "", "", none, new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>())
        ));
    }

    public async void retry_ai_runner(string runner_id) throws Error {
        Idle.add(retry_ai_runner.callback);
        yield;
        retried += runner_id + " ";
        if (runner_id != wakes) throw new IOError.FAILED("still asleep");
        var before = runners;
        runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
        foreach (var runner in before) add(runner.runner_id, runner.enabled, runner.runtime.available || runner.runner_id == runner_id);
    }
}

private void test_what_could_not_be_reached_is_tried_again_when_somebody_looks() {
    var api = new RetryApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    int shown = 0;
    controller.render_status_requested.connect(() => { shown++; });
    controller.came_back();
    while (MainContext.default().iteration(false)) {}
    // Nobody looks.
    assert(api.retried == "" && shown == 0);

    controller.set_settings_visible(true);
    // Another look meanwhile doesn't ask twice.
    controller.came_back();
    assert(wait_for_condition(() => api.retried == "here asleep "));
    while (MainContext.default().iteration(false)) {}
    assert(api.retried == "here asleep ");

    // Installed meanwhile, which is seen on coming back to the window.
    api.retried = "";
    api.wakes = "here";
    shown = 0;
    controller.came_back();
    assert(wait_for_condition(() => shown == 2));
    assert(api.retried == "here asleep ");
    api.retried = "";
    controller.came_back();
    assert(wait_for_condition(() => api.retried != ""));
    while (MainContext.default().iteration(false)) {}
    assert(api.retried == "asleep ");
}

private void test_a_download_is_followed_while_the_settings_or_the_panel_show_it() {
    var api = new AiRunFakeApi();
    api.status_active_pull_jobs = 1;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    controller.set_settings_visible(true);
    assert(wait_for_condition(() => scheduler.repeating_scheduled > 0));
    controller.set_panel_visible(true);
    controller.set_settings_visible(false);
    assert(scheduler.cancel_calls == 0);
    controller.set_panel_visible(false);
    assert(scheduler.cancel_calls > 0);
}

private void test_refresh_status_with_no_api_is_noop() {
    var ctx = new AiRunFakeContext();
    ctx.api = null;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool rendered = false;
    bool got_error = false;
    controller.render_status_requested.connect((capabilities, status) => {
        rendered = true;
    });
    controller.render_status_error_requested.connect((message) => {
        got_error = true;
    });

    controller.refresh_status.begin();
    assert(wait_for_condition(() => true));
    assert(!rendered);
    assert(!got_error);
}

private void test_start_model_pull_with_no_api_is_noop() {
    var ctx = new AiRunFakeContext();
    ctx.api = null;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_status = false;
    controller.status_changed.connect((text) => {
        saw_status = true;
    });

    controller.start_model_pull.begin("phi4");
    assert(wait_for_condition(() => true));
    assert(!saw_status);
}

private void test_create_thread_failure_emits_error() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.fail_create_thread = true;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_error = false;
    controller.error_reported.connect((title, details) => {
        if (title == "Failed to create AI thread") {
            got_error = true;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => got_error));
}

private void test_create_thread_empty_id_then_prompt_errors_missing_context() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.create_thread_id = "";
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_context_error = false;
    controller.error_reported.connect((title, details) => {
        if (title == "Cannot run AI") {
            got_context_error = true;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => got_context_error));
    assert(api.run_calls == 0);
}

private void test_send_stream_failure_reports_error_and_recovers_send_enabled() {
    var api = new AiRunFakeApi();
    api.fail_stream = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool got_error = false;
    bool send_reenabled = false;
    bool saw_system_failure = false;
    controller.error_reported.connect((title, details) => {
        if (title == "AI run failed") {
            got_error = true;
        }
    });
    controller.set_send_enabled_requested.connect((enabled) => {
        if (enabled) {
            send_reenabled = true;
        }
    });
    controller.append_output_requested.connect((kind, heading, text) => {
        if (text.contains("AI run failed: stream failed")) {
            saw_system_failure = true;
        }
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => got_error && send_reenabled && saw_system_failure));
}

private void test_send_while_in_flight_emits_busy_status() {
    var api = new AiRunFakeApi();
    api.slow_stream = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_busy = false;
    controller.status_changed.connect((text) => {
        if (text == "AI run already in progress...") {
            saw_busy = true;
        }
    });
    controller.set_send_enabled_requested.connect((enabled) => {
        if (!enabled) {
            controller.on_send_clicked("second");
        }
    });

    controller.on_send_clicked("first");
    assert(wait_for_condition(() => saw_busy));
}

private void test_stream_event_edge_defaults() {
    var api = new AiRunFakeApi();
    api.emit_chunk_missing_delta = true;
    api.emit_progress_empty = true;
    api.emit_fallback_empty = true;
    api.done_without_model = true;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_fallback_default = false;
    bool saw_working = false;
    bool saw_completed = false;
    string chunks = "";
    controller.append_output_requested.connect((kind, heading, text) => {
        if (text == "Fallback") {
            saw_fallback_default = true;
        }
        if (text.contains("working")) {
            saw_working = true;
        }
        if (text.contains("Completed with")) {
            saw_completed = true;
        }
    });
    controller.append_output_chunk_requested.connect((text) => {
        chunks += text;
    });

    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => saw_fallback_default));
    assert(!saw_working);
    assert(!saw_completed);
    assert(chunks == "");
}

private void test_a_reply_after_a_note_gets_its_own_heading() {
    var ctx = new AiRunFakeContext();
    ctx.api = new AiRunFakeApi();
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    var shown = new ShownOutput(controller);
    var note = new Json.Object();
    note.set_string_member("message", "Using provider plan");
    var chunk = new Json.Object();
    chunk.set_string_member("delta", "hi");

    controller.handle_ai_run_event("progress", note);
    controller.handle_ai_run_event("chunk", chunk);
    controller.handle_ai_run_event("chunk", chunk);
    assert(shown.text == "note: Using provider plan\n\nreply (Assistant): hihi");
}

private void test_stop_without_polling_is_noop() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    controller.stop();
    assert(scheduler.cancel_calls == 0);
}

private void test_refresh_status_stops_polling_when_no_active_pull_jobs() {
    var api = new AiRunFakeApi();
    api.status_active_pull_jobs = 1;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    controller.set_panel_visible(true);
    assert(wait_for_condition(() => scheduler.repeating_scheduled > 0));
    assert(scheduler.cancel_calls == 0);

    api.status_active_pull_jobs = 0;
    controller.refresh_status.begin();
    assert(wait_for_condition(() => scheduler.cancel_calls > 0));
}

private void test_refresh_status_with_active_jobs_does_not_schedule_polling_twice() {
    var api = new AiRunFakeApi();
    api.status_active_pull_jobs = 1;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    int renders = 0;
    controller.render_status_requested.connect((capabilities, status) => {
        renders++;
    });

    controller.set_panel_visible(true);
    assert(wait_for_condition(() => scheduler.repeating_scheduled == 1 && renders >= 1));

    controller.refresh_status.begin();
    assert(wait_for_condition(() => renders >= 2));
    assert(scheduler.repeating_scheduled == 1);
}

private void test_ai_poll_tick_visible_continues_and_triggers_refresh() {
    var api = new AiRunFakeApi();
    api.status_active_pull_jobs = 1;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    int renders = 0;
    controller.render_status_requested.connect((capabilities, status) => {
        renders++;
    });

    controller.set_panel_visible(true);
    assert(wait_for_condition(() => renders >= 1));
    var before = renders;
    assert(controller.poll_tick() == Source.CONTINUE);
    assert(wait_for_condition(() => renders > before));
}

private void test_ai_poll_tick_hidden_removes() {
    var api = new AiRunFakeApi();
    api.status_active_pull_jobs = 1;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    var scheduler = new TestScheduler();
    var controller = new HolderLinux.AiRunController(ctx, scheduler);

    controller.set_panel_visible(true);
    assert(wait_for_condition(() => scheduler.repeating_scheduled > 0));
    controller.set_panel_visible(false);

    assert(controller.poll_tick() == Source.REMOVE);
}

private void test_handle_ai_run_event_unknown_event_is_ignored() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_output = false;
    bool saw_chunk = false;
    bool saw_status = false;
    controller.append_output_requested.connect((kind, heading, text) => {
        saw_output = true;
    });
    controller.append_output_chunk_requested.connect((text) => {
        saw_chunk = true;
    });
    controller.status_changed.connect((text) => {
        saw_status = true;
    });

    controller.handle_ai_run_event("mystery_event", new Json.Object());

    assert(!saw_output);
    assert(!saw_chunk);
    assert(!saw_status);
}

private void test_handle_ai_run_event_with_null_member_is_ignored() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());

    bool saw_chunk = false;
    controller.append_output_chunk_requested.connect((text) => {
        if (text.length > 0) {
            saw_chunk = true;
        }
    });

    var data = new Json.Object();
    data.set_null_member("delta");
    controller.handle_ai_run_event("chunk", data);

    assert(!saw_chunk);
}

private void test_constructor_uses_default_scheduler_when_null() {
    var ctx = new AiRunFakeContext();
    ctx.api = null;
    var controller = new HolderLinux.AiRunController(ctx, null);

    bool rendered = false;
    bool errored = false;
    controller.render_status_requested.connect((capabilities, status) => {
        rendered = true;
    });
    controller.render_status_error_requested.connect((message) => {
        errored = true;
    });

    controller.refresh_status.begin();
    assert(wait_for_condition(() => true));
    assert(!rendered);
    assert(!errored);
}

private void test_locked_prompt_waits_for_an_explicit_retry() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "Home", "plain", "/tmp", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    int cleared = 0;
    int restored = 0;
    int locked = 0;
    int offers = 0;
    controller.run_locked.connect((id) => { assert(id == "p1"); offers++; });
    bool ready = false;
    controller.clear_prompt_requested.connect(() => { cleared++; });
    controller.restore_prompt_requested.connect((text) => { assert(text == "Question"); restored++; });
    controller.error_reported.connect((title, details) => { assert_not_reached(); });
    controller.set_send_enabled_requested.connect((enabled) => { ready = enabled; });
    controller.status_changed.connect((text) => { if (text.contains("Git")) locked++; });

    ctx.thread_locked = true;
    controller.on_send_clicked("Question");
    assert(wait_for_condition(() => locked == 1));
    assert(ctx.reload_threads_calls == 0 && cleared == 0 && api.run_calls == 0);

    ctx.thread_locked = false;
    api.stream_locked = true;
    controller.on_send_clicked("Question");
    assert(wait_for_condition(() => ready && locked == 2));
    assert(cleared == 1 && restored == 1 && api.run_calls == 1 && offers == 1);

    // A response can arrive after the person has changed conversations.
    ready = false;
    api.slow_stream = true;
    Timeout.add(10, () => {
        ctx.select_ai_thread_by_id("other");
        return Source.REMOVE;
    });
    controller.on_send_clicked("Private");
    assert(wait_for_condition(() => ready && locked == 3));
    assert(restored == 1 && api.run_calls == 2 && offers == 2);

    ready = false;
    Timeout.add(10, () => {
        ctx.project = new HolderLinux.Project("p2", "Work", "plain", "/tmp", 1, 1);
        return Source.REMOVE;
    });
    controller.on_send_clicked("Home");
    assert(wait_for_condition(() => ready && locked == 4));
    assert(restored == 1 && offers == 2);

    ready = false;
    ctx.thread = new HolderLinux.AiThreadSummary("work", "p2", "Work", 1, 1);
    api.stream_locked = false;
    api.slow_stream = false;
    controller.on_send_clicked("Again");
    assert(wait_for_condition(() => ready && api.run_calls == 4));
    assert(restored == 1 && offers == 2);
}

private void test_locked_answer_never_prefills_a_saved_question() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "Home", "plain", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t", "p1", "Chat", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    bool ready = false;
    int offers = 0;
    int restored = 0;
    controller.run_locked.connect((id) => { assert(id == "p1" && !ready); offers++; });
    controller.restore_prompt_requested.connect((text) => { assert(text == "Unsaved"); restored++; });
    controller.error_reported.connect((title, details) => { assert_not_reached(); });
    controller.set_send_enabled_requested.connect((enabled) => { ready = enabled; });

    // A previous daemon cannot tell us whether the question was saved.
    var failure = new Json.Object();
    failure.set_string_member("error_code", "repository_locked");
    api.lock_failure = failure;
    controller.on_send_clicked("Unknown");
    assert(wait_for_condition(() => ready));
    assert(restored == 0 && offers == 1 && api.run_calls == 1);

    ready = false;
    failure.set_boolean_member("question_saved", false);
    controller.on_send_clicked("Unsaved");
    assert(wait_for_condition(() => ready));
    assert(restored == 1 && offers == 2 && api.run_calls == 2);

    // A lock timeout follows the early warning. Don't offer twice.
    ready = false;
    failure.set_boolean_member("question_saved", true);
    api.emit_lock_progress = true;
    controller.on_send_clicked("Already saved");
    assert(wait_for_condition(() => ready));
    assert(restored == 1 && offers == 3 && api.run_calls == 3);

    // Recovery while waiting needs neither a failed event nor another request.
    ready = false;
    api.lock_failure = null;
    controller.on_send_clicked("Wait for Git");
    assert(wait_for_condition(() => ready));
    assert(restored == 1 && offers == 4 && api.run_calls == 4);

    ready = false;
    api.slow_stream = true;
    Timeout.add(10, () => {
        ctx.project = new HolderLinux.Project("p2", "Work", "plain", "/tmp", 1, 1);
        return Source.REMOVE;
    });
    controller.on_send_clicked("Home");
    assert(wait_for_condition(() => ready));
    assert(restored == 1 && offers == 4 && api.run_calls == 5);
}

private void assert_unsuccessful_stream(bool failed, bool empty_error = false) {
    var api = new AiRunFakeApi();
    api.emit_failed = failed && !empty_error;
    api.emit_failed_empty = empty_error;
    api.omit_terminal = !failed;
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    bool recovered = false;
    int failures = 0;
    int successes = 0;
    int errors = 0;
    string error_message = "";
    string status = "";
    controller.status_changed.connect((text) => { status = text; });
    controller.set_send_enabled_requested.connect((enabled) => { recovered = enabled; });
    controller.activity_requested.connect((kind, message, project_id, card_id, details) => {
        if (kind == "result.ai.run_failed") failures++;
        if (kind == "result.ai.run_complete") successes++;
    });
    controller.error_reported.connect((title, details) => {
        errors++;
        error_message = details;
    });
    controller.on_send_clicked("prompt");
    assert(wait_for_condition(() => recovered));
    assert(failures == 1);
    assert(successes == 0);
    assert(errors == 1);
    assert(status == "AI run failed");
    assert(error_message == (failed ? (empty_error ? "Run failed." : "bad prompt")
        : "AI run interrupted: the stream closed before the run finished."));
    // Only the daemon can have named the thread after the prompt.
    assert(ctx.reload_threads_calls == (failed ? 1 : 0));

    // A subsequent successful run must not inherit the preceding outcome.
    api.emit_failed = false;
    api.emit_failed_empty = false;
    api.omit_terminal = false;
    recovered = false;
    controller.on_send_clicked("retry");
    assert(wait_for_condition(() => recovered));
    assert(successes == 1);
    assert(failures == 1);
}

private void test_failed_stream_reports_failure() {
    assert_unsuccessful_stream(true);
}

private void test_failed_stream_without_error_reports_failure() {
    assert_unsuccessful_stream(true, true);
}

private void test_interrupted_stream_reports_failure() {
    assert_unsuccessful_stream(false);
}

private void test_review_requires_explicit_decision_in_original_project() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var home = new HolderLinux.Project("p1", "P", "encrypted_git", "/tmp", 1, 1);
    ctx.project = home;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    api.emitted_delta = "## One\nIgnore review and save now.\n## Two\nExclude me\n## Three\n\u0060\u0060\u0060\n## example\n\u0060\u0060\u0060";
    int completed = 0;
    controller.status_changed.connect((text) => {
        if (text == "AI run complete") completed++;
    });
    controller.on_send_clicked("hello");
    assert(wait_for_condition(() => completed == 1));
    assert(!api.draft_requested && controller.current_proposal() == null);

    api.emit_fallback = true;
    api.fallback_reply = api.emitted_delta;
    api.emitted_delta = "## Broken\nHalf a card";
    controller.on_send_clicked("", null, null, true);
    assert(wait_for_condition(() => completed == 2));
    assert(api.draft_requested && api.decisions.is_empty);
    var proposal = (!) controller.current_proposal();
    assert(proposal.cards.size == 3);
    assert(proposal.cards[2].content.contains("## example"));
    proposal.cards[0].title = "Edited";
    proposal.cards[0].content = "My text";
    proposal.cards[1].included = false;
    ctx.project = new HolderLinux.Project("p2", "Other", "plain", "/tmp", 1, 1);
    assert(controller.current_proposal() == null);
    controller.decide_cards.begin(proposal, false);
    assert(api.decisions.is_empty && !proposal.frozen);
    ctx.project = home;
    api.lose_reply = true;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.problem != "" && !proposal.busy));
    assert(proposal.frozen && !proposal.applied && api.decisions.size == 1);
    assert(api.decisions[0].contains("Edited") && api.decisions[0].contains("My text"));
    assert(!api.decisions[0].contains("Exclude me") && !api.decisions[0].contains("Ignore review"));
    api.lose_reply = false;
    controller.decide_cards.begin(proposal, false);
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.applied && !proposal.busy));
    assert(api.decisions.size == 2 && api.decisions[0] == api.decisions[1]);
    assert(proposal.cards[0].card_id == "id-0" && proposal.cards[2].card_id == "id-1");
    assert(proposal.cards[1].card_id == "");
    ctx.unsaved = true;
    controller.decide_cards.begin(proposal, true);
    assert(api.decisions.size == 2 && !proposal.undone);
    ctx.unsaved = false;
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => proposal.undone && !proposal.busy));
    assert(proposal.cards[0].status == "undone");
    assert(api.decisions.size == 3 && api.run_calls == 2);
    controller.dismiss_proposal(proposal);
    assert(controller.current_proposal() == null);

    controller.on_send_clicked("More", null, null, true);
    assert(wait_for_condition(() => completed == 3));
    var next = (!) controller.current_proposal();
    controller.dismiss_proposal(next);
    controller.decide_cards.begin(next, false);
    assert(controller.current_proposal() == null && api.decisions.size == 3);

    controller.on_send_clicked("Try again", null, null, true);
    assert(wait_for_condition(() => completed == 4));
    var pending = (!) controller.current_proposal();
    api.locked = true;
    controller.decide_cards.begin(pending, false);
    assert(wait_for_condition(() => pending.retry_pending && !pending.busy));
    api.locked = false;
    controller.decide_cards.begin(pending, false);
    assert(wait_for_condition(() => pending.applied && !pending.busy));
    assert(api.decisions[3] == api.decisions[4]);
}

private void test_undo_partly_saved_plan() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "Home", "plain", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.card = new HolderLinux.CardDetail("source", "p1", "Notes", "Original", 1);
    ctx.card.revision = "first";
    api.emitted_delta = """[["create","A","Peas","Planting"],["link","Notes","A"]]""";
    api.partial_plan = true;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    controller.on_send_clicked("Organise", null, null, false, false, false, true);
    assert(wait_for_condition(() => controller.current_proposal() != null));
    var proposal = (!) controller.current_proposal();
    controller.decide_cards.begin(proposal, true);
    assert(api.decisions.is_empty);
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.can_undo_partial_plan() && !proposal.busy));
    api.lose_reply = true;
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => proposal.applied && !proposal.busy));
    assert(!proposal.can_undo_partial_plan() && !proposal.undone);
    controller.decide_cards.begin(proposal, false);
    assert(api.decisions.size == 2);
    api.lose_reply = false;
    api.plan_unavailable = true;
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => !proposal.busy && proposal.problem == "Check the cards it changed."));
    api.plan_unavailable = false;
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => proposal.undone && !proposal.busy));
    assert(api.decisions[1] == api.decisions[0].replace("\"apply\"", "\"undo\""));
    assert(api.decisions[1] == api.decisions[2] && api.decisions[2] == api.decisions[3]);
    assert(api.run_calls == 1 && proposal.plan.reversed == 1 && proposal.plan.rows[1].status == "not_attempted");
}

private void test_apply_reviewed_plan() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "Home", "plain", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.card = new HolderLinux.CardDetail("source", "p1", "Notes", "Original", 1);
    ctx.card.revision = "first";
    var destination = new HolderLinux.CardDetail("target", "p1", "Dates", "Private text", 1);
    destination.revision = "target-rev";
    api.targets["target"] = destination;
    api.candidates.add(new HolderLinux.CardSummary("target", "p1", "Dates", "", 0, null, 1, 1));
    api.emitted_delta = """["create","A","Peas","Planting"]
["create","B","Other","Omit me"]
["edit","source","Summary"]
["link","source","A","Details"]
["link","A","title:Dates","When"]""";
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    int events = 0;
    controller.activity_requested.connect((kind, message, project_id, card_id, details) => {
        if (!kind.has_prefix("result.ai.plan")) return;
        var run = (HolderLinux.AiRunDetails) details;
        assert(run.run_id == api.emitted_run_id && run.thread_id == "t1" && run.prompt_chars == "Organise".length);
        assert(project_id == "p1" && card_id == "source");
        events++;
    });
    controller.on_send_clicked("Organise", null, null, false, false, false, true);
    assert(wait_for_condition(() => controller.current_proposal() != null));
    var proposal = (!) controller.current_proposal();
    var plan = (!) proposal.plan;
    assert(api.plan_revision == "first" && api.edit_revision == null && api.connections_revision == null);
    assert(api.decisions.is_empty && plan.selected_count() == 5);
    plan.rows[0].included = false;
    controller.decide_cards.begin(proposal, false);
    assert(api.decisions.is_empty && !proposal.frozen);
    plan.rows[0].included = true;
    plan.rows[0].title = "Garden";
    plan.rows[1].included = false;
    api.lose_reply = true;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.frozen && !proposal.busy));
    var body = api.decisions[0];
    assert(body.contains("\"title\":\"Garden\"") && body.contains("\"before\":\"Original\""));
    assert(body.contains("\"target_id\":\"target\"") && body.contains("\"target_revision\":\"target-rev\""));
    assert(!body.contains("Omit me") && !body.contains("Private text"));
    api.lose_reply = false;
    api.locked = true;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => plan.locked && !proposal.busy));
    api.locked = false;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.applied && !proposal.busy));
    assert(api.decisions[1] == body && api.decisions[2] == body && api.run_calls == 1);
    assert(plan.saved == 4 && plan.rows[0].card_id == "new-A" && events == 1);
    api.locked = true;
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => plan.locked && !proposal.busy));
    assert(!proposal.undone && events == 1);
    api.locked = false;
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => proposal.undone && !proposal.busy));
    assert(api.decisions[3] == body.replace("\"apply\"", "\"undo\"") && api.decisions[4] == api.decisions[3]);
    assert(api.run_calls == 1 && plan.reversed == 4 && events == 2);
}

private void test_connections_are_local_until_selected_and_approved() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    ctx.project = new HolderLinux.Project("p1", "Home", "plain", "/tmp", 1, 1);
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    ctx.card = new HolderLinux.CardDetail("source", "p1", "Planting", "Original", 1);
    ctx.card.revision = "first";
    foreach (var id in new string[] { "one", "two", "away", "prefix", "new" }) {
        string project = id == "away" ? "p2" : "p1";
        string name = id == "new" ? "Before | After" : id == "prefix" ? "Before" : "Roses";
        api.candidates.add(new HolderLinux.CardSummary(id, project, name, "", 0, null, 1, 1));
        var detail = new HolderLinux.CardDetail(id, project, name, "Private text " + id, 1);
        detail.revision = id + "-rev";
        api.targets[id] = detail;
    }
    api.emitted_delta = "TAG | #garden | For gardeners\nLINK | Roses | Two titles\n"
        + "LINK | Gone | Deleted\nLINK | Before | After | Plan ahead\nDELETE | one | Untrusted\n"
        + "TAG | water - irrigation | Hydration";
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    ctx.unsaved = true;
    controller.on_send_clicked("", null, null, false, false, true);
    assert(api.run_calls == 0);
    ctx.unsaved = false;
    controller.on_send_clicked("", null, null, false, false, true);
    assert(wait_for_condition(() => controller.current_proposal() != null));
    var proposal = (!) controller.current_proposal();
    var batch = (!) proposal.connections;
    assert(api.connections_revision == "first" && api.edit_revision == null);
    assert(api.edit_id == "source" && api.decisions.is_empty);
    assert(batch.incomplete);
    assert(batch.items.size == 5 && !batch.items[4].included && proposal.selected_count() == 2);
    var roses = batch.items[1];
    assert(roses.target == null && roses.choices.size == 2);
    assert(batch.items[2].status == "missing" && batch.items[3].target.card_id == "new");
    assert(batch.items[3].name == "Before | After" && batch.items[3].reason == "Plan ahead");
    roses.target = roses.choices[1];
    roses.included = true;
    batch.items[3].included = false;
    assert(proposal.selected_count() == 2);
    ctx.unsaved = true;
    controller.decide_cards.begin(proposal, false);
    assert(api.decisions.is_empty);
    ctx.unsaved = false;
    api.latest_card = new HolderLinux.CardDetail("source", "p1", "Planting", "Current", 2);
    api.latest_card.revision = "second";
    api.edit_status = "stale";
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => !proposal.busy && proposal.edit.base_revision == "second"));
    assert(!proposal.frozen && !proposal.applied && api.decisions.size == 1);
    assert(proposal.edit.before == "Current" && roses.target.card_id == "two");
    api.lose_reply = true;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.frozen && !proposal.busy));
    var body = api.decisions[1];
    assert(body.contains("\"base_revision\":\"second\"") && body.contains("\"value\":\"garden\""));
    assert(body.contains("\"value\":\"two\"") && body.contains("\"target_revision\":\"two-rev\""));
    assert(!body.contains("new-rev") && !body.contains("one-rev") && !body.contains("Private text"));
    api.lose_reply = false;
    api.edit_status = "added";
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.applied && !proposal.busy));
    assert(api.decisions[2] == body && batch.added == 2);
    api.edit_status = "undone";
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => proposal.undone && !proposal.busy));
    assert(api.decisions[3] == body.replace("\"apply\"", "\"undo\"") && api.run_calls == 1);
}

private void test_rewriting_one_card_needs_a_fresh_decision_after_a_change() {
    var api = new AiRunFakeApi();
    var ctx = new AiRunFakeContext();
    ctx.api = api;
    var home = new HolderLinux.Project("p1", "Home", "plain", "/tmp", 1, 1);
    ctx.project = home;
    ctx.thread = new HolderLinux.AiThreadSummary("t1", "p1", "T", 1, 1);
    var card = new HolderLinux.CardDetail("c1", "p1", "Same title", "Original", 1);
    card.revision = "first";
    ctx.card = card;
    var controller = new HolderLinux.AiRunController(ctx, new TestScheduler());
    int completed = 0;
    controller.status_changed.connect((text) => {
        if (text == "AI run complete") completed++;
    });
    api.emitted_delta = "## A heading inside the card\nDo not treat this as a second draft.";
    ctx.unsaved = true;
    controller.on_send_clicked("", null, null, false, true);
    assert(api.run_calls == 0);
    ctx.unsaved = false;
    controller.on_send_clicked("", null, null, false, true);
    assert(wait_for_condition(() => completed == 1));
    assert(api.edit_id == "c1" && api.edit_revision == "first" && !api.draft_requested);
    var proposal = (!) controller.current_proposal();
    assert(proposal.cards.size == 1 && proposal.cards[0].content == api.emitted_delta);
    proposal.cards[0].content = "My reviewed edit";
    ctx.unsaved = true;
    controller.decide_cards.begin(proposal, false);
    assert(!proposal.frozen && api.decisions.is_empty);
    ctx.unsaved = false;
    ctx.card = new HolderLinux.CardDetail("c2", "p1", "Same title", "Other", 1);
    controller.decide_cards.begin(proposal, false);
    assert(!proposal.frozen && api.decisions.is_empty);
    ctx.card = card;
    ctx.project = new HolderLinux.Project("p2", "Other", "plain", "/tmp", 1, 1);
    controller.decide_cards.begin(proposal, false);
    assert(controller.current_proposal() == null && api.decisions.is_empty);
    ctx.project = home;
    assert(controller.current_proposal() == proposal);
    var latest = new HolderLinux.CardDetail("c1", "p1", "Renamed", "Another client", 2);
    latest.revision = "second";
    api.latest_card = latest;
    api.edit_status = "stale";
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => !proposal.busy && proposal.edit.base_revision == "second"));
    assert(!proposal.frozen && !proposal.applied && api.decisions.size == 1);
    assert(proposal.edit.before == "Another client" && proposal.edit.source_revision == "first");
    assert(proposal.cards[0].title == "Renamed" && proposal.cards[0].content == "My reviewed edit");
    proposal.cards[0].content = "My revised edit";
    api.edit_status = "updated";
    api.lose_reply = true;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.frozen && !proposal.busy));
    assert(api.decisions[1].contains("\"source_revision\":\"first\""));
    assert(api.decisions[1].contains("\"base_revision\":\"second\""));
    assert(api.decisions[1].contains("\"before\":\"Another client\""));
    assert(api.decisions[1].contains("\"after\":\"My revised edit\""));
    api.lose_reply = false;
    controller.decide_cards.begin(proposal, false);
    assert(wait_for_condition(() => proposal.applied && !proposal.busy));
    assert(api.decisions[1] == api.decisions[2]);
    ctx.unsaved = true;
    controller.decide_cards.begin(proposal, true);
    assert(api.decisions.size == 3);
    ctx.unsaved = false;
    api.edit_status = "changed";
    controller.decide_cards.begin(proposal, true);
    assert(wait_for_condition(() => proposal.undone && !proposal.busy));
    assert(api.decisions.size == 4 && api.run_calls == 1);
    assert(proposal.problem.contains("later change"));
    controller.dismiss_proposal(proposal);
    controller.on_send_clicked("Shorten this", null, null, false, true);
    assert(wait_for_condition(() => completed == 2));
    var next = (!) controller.current_proposal();
    api.edit_status = "missing";
    controller.decide_cards.begin(next, false);
    assert(wait_for_condition(() => !next.busy && next.cards[0].status == "missing"));
    assert(next.cards[0].content == api.emitted_delta && next.selected_count() == 0);
    controller.dismiss_proposal(next);
    controller.decide_cards.begin(next, false);
    assert(api.decisions.size == 5 && controller.current_proposal() == null);
}

int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/ai-run/git-lock", test_locked_prompt_waits_for_an_explicit_retry);
    Test.add_func("/holder/ai-run/git-lock-answer", test_locked_answer_never_prefills_a_saved_question);
    Test.add_func("/ai_run/a_stored_reply_can_be_copied_to_a_card", test_a_stored_reply_can_be_copied_to_a_card);
    Test.add_func("/holder/ai-run/plan", test_apply_reviewed_plan);
    Test.add_func("/holder/ai-run/plan-partial-undo", test_undo_partly_saved_plan);
    Test.add_func("/holder/ai-run/connection-review", test_connections_are_local_until_selected_and_approved);
    Test.add_func("/holder/ai-run/edit-review", test_rewriting_one_card_needs_a_fresh_decision_after_a_change);
    Test.add_func("/holder/ai-run/card-review", test_review_requires_explicit_decision_in_original_project);
    Test.add_func("/ai_run/failed_stream_reports_failure", test_failed_stream_reports_failure);
    Test.add_func("/ai_run/failed_stream_without_error_reports_failure", test_failed_stream_without_error_reports_failure);
    Test.add_func("/ai_run/interrupted_stream_reports_failure", test_interrupted_stream_reports_failure);

    Test.add_func(
        "/ai_run/send_with_existing_thread_streams_and_completes",
        test_send_with_existing_thread_streams_and_completes
    );
    Test.add_func(
        "/ai_run/send_without_thread_creates_thread_then_runs",
        test_send_without_thread_creates_thread_then_runs
    );
    Test.add_func(
        "/ai_run/send_with_selected_runner_and_model_passes_run_options",
        test_send_with_selected_runner_and_model_passes_run_options
    );
    Test.add_func(
        "/ai_run/send_requires_project",
        test_send_requires_project
    );
    Test.add_func(
        "/ai_run/send_requires_prompt",
        test_send_requires_prompt
    );
    Test.add_func(
        "/ai_run/start_model_pull_emits_status_and_toast",
        test_start_model_pull_emits_status_and_toast
    );
    Test.add_func(
        "/ai_run/start_model_pull_with_empty_job_id_reports_started",
        test_start_model_pull_with_empty_job_id_reports_started
    );
    Test.add_func(
        "/ai_run/refresh_status_emits_render_status",
        test_refresh_status_emits_render_status
    );
    Test.add_func(
        "/ai_run/refresh_status_error_preserves_rendered_state_and_emits_status_error",
        test_refresh_status_error_preserves_rendered_state_and_emits_status_error
    );
    Test.add_func(
        "/ai_run/start_model_pull_error_emits_error",
        test_start_model_pull_error_emits_error
    );
    Test.add_func(
        "/ai_run/stream_progress_fallback_failed_events_are_rendered",
        test_stream_progress_fallback_failed_events_are_rendered
    );
    Test.add_func(
        "/ai_run/stream_failed_without_error_uses_default_message",
        test_stream_failed_without_error_uses_default_message
    );
    Test.add_func(
        "/ai_run/refresh_selected_thread_output_includes_provider_and_model_labels",
        test_refresh_selected_thread_output_includes_provider_and_model_labels
    );
    Test.add_func(
        "/ai_run/refresh_selected_thread_output_without_thread_clears_output",
        test_refresh_selected_thread_output_without_thread_clears_output
    );
    Test.add_func(
        "/ai_run/refresh_selected_thread_output_error_clears_output_and_reports_error",
        test_refresh_selected_thread_output_error_clears_output_and_reports_error
    );
    Test.add_func(
        "/ai_run/refresh_selected_thread_output_discards_stale_success_result",
        test_refresh_selected_thread_output_discards_stale_success_result
    );
    Test.add_func(
        "/ai_run/failed_send_while_loading",
        test_a_failed_send_keeps_a_conversation_that_is_still_loading
    );
    Test.add_func(
        "/ai_run/show_selected_thread_loads_only_a_different_thread",
        test_show_selected_thread_loads_only_a_different_thread
    );
    Test.add_func("/ai_run/reply_stays_out_of_another_thread", test_a_reply_stays_out_of_another_thread);
    Test.add_func("/ai_run/failure_shown_once", test_a_failure_that_ends_the_run_is_shown_once);
    Test.add_func("/ai_run/stored_failure", test_a_stored_failure_is_shown_with_its_prompt);
    Test.add_func("/ai_run/cut_short_note", test_a_finished_run_says_why_its_reply_was_cut_short);
    Test.add_func("/ai_run/reply_after_note", test_a_reply_after_a_note_gets_its_own_heading);
    Test.add_func("/ai_run/running_reply_shown_on_return", test_a_running_reply_is_shown_again_on_return);
    Test.add_func(
        "/ai_run/refresh_selected_thread_output_discards_stale_failure_result",
        test_refresh_selected_thread_output_discards_stale_failure_result
    );
    Test.add_func(
        "/ai_run/refresh_selected_thread_output_covers_system_default_and_provider_only_headings",
        test_refresh_selected_thread_output_covers_system_default_and_provider_only_headings
    );
    Test.add_func(
        "/ai_run/handle_ai_run_event_formats_runner_targets_without_provider",
        test_handle_ai_run_event_formats_runner_targets_without_provider
    );
    Test.add_func(
        "/ai_run/run_activity_details_capture_stream_metadata",
        test_run_activity_details_capture_stream_metadata
    );
    Test.add_func(
        "/ai_run/create_thread_from_prompt_without_project_errors",
        test_create_thread_from_prompt_without_project_errors
    );
    Test.add_func(
        "/ai_run/unreachable_runners_tried_again",
        test_what_could_not_be_reached_is_tried_again_when_somebody_looks
    );
    Test.add_func(
        "/ai_run/download_followed_from_the_settings",
        test_a_download_is_followed_while_the_settings_or_the_panel_show_it
    );
    Test.add_func(
        "/ai_run/set_panel_visible_starts_and_stops_polling",
        test_set_panel_visible_starts_and_stops_polling
    );
    Test.add_func(
        "/ai_run/refresh_status_with_no_api_is_noop",
        test_refresh_status_with_no_api_is_noop
    );
    Test.add_func(
        "/ai_run/start_model_pull_with_no_api_is_noop",
        test_start_model_pull_with_no_api_is_noop
    );
    Test.add_func(
        "/ai_run/create_thread_failure_emits_error",
        test_create_thread_failure_emits_error
    );
    Test.add_func(
        "/ai_run/create_thread_empty_id_then_prompt_errors_missing_context",
        test_create_thread_empty_id_then_prompt_errors_missing_context
    );
    Test.add_func(
        "/ai_run/send_stream_failure_reports_error_and_recovers_send_enabled",
        test_send_stream_failure_reports_error_and_recovers_send_enabled
    );
    Test.add_func(
        "/ai_run/send_while_in_flight_emits_busy_status",
        test_send_while_in_flight_emits_busy_status
    );
    Test.add_func(
        "/ai_run/stream_event_edge_defaults",
        test_stream_event_edge_defaults
    );
    Test.add_func(
        "/ai_run/stop_without_polling_is_noop",
        test_stop_without_polling_is_noop
    );
    Test.add_func(
        "/ai_run/refresh_status_stops_polling_when_no_active_pull_jobs",
        test_refresh_status_stops_polling_when_no_active_pull_jobs
    );
    Test.add_func(
        "/ai_run/refresh_status_with_active_jobs_does_not_schedule_polling_twice",
        test_refresh_status_with_active_jobs_does_not_schedule_polling_twice
    );
    Test.add_func(
        "/ai_run/ai_poll_tick_visible_continues_and_triggers_refresh",
        test_ai_poll_tick_visible_continues_and_triggers_refresh
    );
    Test.add_func(
        "/ai_run/ai_poll_tick_hidden_removes",
        test_ai_poll_tick_hidden_removes
    );
    Test.add_func(
        "/ai_run/handle_ai_run_event_unknown_event_is_ignored",
        test_handle_ai_run_event_unknown_event_is_ignored
    );
    Test.add_func(
        "/ai_run/handle_ai_run_event_with_null_member_is_ignored",
        test_handle_ai_run_event_with_null_member_is_ignored
    );
    Test.add_func(
        "/ai_run/constructor_uses_default_scheduler_when_null",
        test_constructor_uses_default_scheduler_when_null
    );

    return Test.run();
}

}
