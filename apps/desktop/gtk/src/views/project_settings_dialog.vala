namespace HolderLinux {

// One project's settings. See docs/settings.md for where a new one goes.
public class ProjectSettingsDialog : SettingsDialog {
    internal SharingSettings sharing { get; private set; }
    internal SyncSettings sync { get; private set; }
    internal StorageSettings storage { get; private set; }
    internal CardTitlesSection card_titles { get; private set; }
    internal OverridesSettings? overrides { get; private set; }

    public ProjectSettingsDialog(IHolderApi api, Project project, SharingSettings sharing, SyncSettings sync,
                                 StorageSettings storage, Settings? settings) {
        base(project.label);
        this.sharing = sharing;
        add_category(sharing.page, SharingSettings.summary(project));
        sharing.refresh.begin();
        this.sync = sync;
        add_category(sync.page, sync.summary());
        sync.changed.connect(() => { set_summary("sync", this.sync.summary()); });
        this.storage = storage;
        add_category(storage.page, "Where files are kept");
        storage.refresh.begin();
        card_titles = new CardTitlesSection();
        add_category(card_titles.page, "The same for everybody");
        card_titles.set_api_client(api);
        card_titles.set_project(project);
        if (settings == null) return;
        var own = new OverridesSettings((!) settings, project, api);
        overrides = own;
        add_category(own.page, own.summary());
        own.changed.connect(() => {
            if (overrides == null) return;
            set_summary("overrides", ((!) overrides).summary());
            search_again();
        });
        own.failed.connect((message) => { show_message(message);
        });
    }
}

}
