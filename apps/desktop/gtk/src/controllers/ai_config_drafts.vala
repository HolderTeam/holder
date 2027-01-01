namespace HolderLinux {

// Validated input for adding or changing another computer that runs models.
public class AiRunnerDraft : Object {
    public const string REQUIRED_MESSAGE = "Give it a name and an address.";

    public string name { get; construct; }
    public string base_url { get; construct; }

    public bool valid {
        get { return name.length > 0 && base_url.length > 0; }
    }

    public string? error_message {
        get { return valid ? null : REQUIRED_MESSAGE; }
    }

    public AiRunnerDraft(string name, string base_url) {
        Object(name: name.strip(), base_url: base_url.strip());
    }
}

// Validated input for saving a cloud provider's API key.
public class AiProviderKeyDraft : Object {
    public const string EMPTY_MESSAGE = "Paste the key first.";

    public string key { get; construct; }

    public bool valid {
        get { return key.length > 0; }
    }

    public string? error_message {
        get { return valid ? null : EMPTY_MESSAGE; }
    }

    public AiProviderKeyDraft(string raw_key) {
        Object(key: raw_key.strip());
    }
}

}
