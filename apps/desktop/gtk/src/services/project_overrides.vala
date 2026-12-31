namespace HolderLinux {

// App settings that somebody chose differently for one project. They are only theirs: nobody else in
// the project gets them.
namespace ProjectOverrides {
    public const string KEY = "project-overrides";

    // What applies in the project.
    public bool get_boolean(Settings settings, string? project_id, string key) {
        var own = project_id == null ? null : chosen(settings, (!) project_id, key);
        return own != null ? ((!) own).get_boolean() : settings.get_boolean(key);
    }

    public bool has(Settings settings, string project_id, string key) {
        return chosen(settings, project_id, key) != null;
    }

    public void set_boolean(Settings settings, string project_id, string key, bool value) {
        var own = new VariantDict(of_project(settings, project_id));
        own.insert_value(key, new Variant.boolean(value));
        store(settings, project_id, own.end());
    }

    // Back to the app's setting.
    public void reset(Settings settings, string project_id, string key) {
        var own = new VariantDict(of_project(settings, project_id));
        own.remove(key);
        store(settings, project_id, own.end());
    }

    private Variant? of_project(Settings settings, string project_id) {
        return settings.get_value(KEY).lookup_value(project_id, VariantType.VARDICT);
    }

    private Variant? chosen(Settings settings, string project_id, string key) {
        return of_project(settings, project_id)?.lookup_value(key, VariantType.BOOLEAN);
    }

    private void store(Settings settings, string project_id, Variant own) {
        var all = new VariantBuilder(new VariantType("a{sa{sv}}"));
        var before = settings.get_value(KEY);
        for (size_t i = 0; i < before.n_children(); i++) {
            var entry = before.get_child_value(i);
            if (entry.get_child_value(0).get_string() != project_id) all.add_value(entry);
        }
        if (own.n_children() > 0) all.add_value(new Variant.dict_entry(new Variant.string(project_id), own));
        settings.set_value(KEY, all.end());
    }
}

}
