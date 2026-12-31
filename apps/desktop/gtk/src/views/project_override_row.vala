namespace HolderLinux {

// In Preferences, under a setting: a project that has it differently. It leads to that project's Overrides.
internal class ProjectOverrideRow : Adw.ActionRow {
    public string project_id { get; private set; }

    public ProjectOverrideRow(Project project, string value) {
        // A title given along with this would still be read as markup.
        Object(use_markup: false, activatable: true, subtitle: "Changed for this project");
        title = "%s: %s".printf(project.label, value);
        project_id = project.project_id;
        add_suffix(new Gtk.Image.from_icon_name("go-next-symbolic"));
    }
}

}
