namespace HolderLinux {

internal enum WorkspacePanel {
    AI_PANEL,
    ASSET_PREVIEW,
    CARD_DETAILS
}

// Remembers how wide a side panel was last dragged and turns it back into a paned position.
// The view owns the Gtk.Paned; this owns the decisions.
internal class PanelWidthTracker : Object {
    private WorkspacePanel panel;

    public int last_width { get; private set; default = -1; }
    public bool user_set { get; private set; default = false; }

    public PanelWidthTracker(WorkspacePanel panel) {
        this.panel = panel;
    }

    public void set_width(int width) {
        if (width > 0) {
            last_width = clamp(width);
            user_set = true;
        } else {
            last_width = -1;
            user_set = false;
        }
    }

    public int width_for_persist() {
        if (!user_set || last_width <= 0) {
            return 0;
        }
        return clamp(last_width);
    }

    public void on_dragged_to(int width) {
        if (width <= 0) {
            return;
        }
        last_width = clamp(width);
        user_set = true;
    }

    // As last dragged, or a share of the window until then.
    public int wanted_width(int window_width) {
        if (user_set && last_width > 0) {
            return last_width;
        }
        switch (panel) {
        case WorkspacePanel.AI_PANEL: return WorkspaceLayout.default_ai_panel_width(window_width);
        case WorkspacePanel.CARD_DETAILS: return WorkspaceLayout.default_card_details_width();
        default: return WorkspaceLayout.default_asset_preview_width(window_width);
        }
    }

    private int clamp(int width) {
        switch (panel) {
        case WorkspacePanel.AI_PANEL: return WorkspaceLayout.clamp_ai_panel_width(width);
        case WorkspacePanel.CARD_DETAILS: return WorkspaceLayout.clamp_card_details_width(width);
        default: return WorkspaceLayout.clamp_asset_preview_width(width);
        }
    }
}

}
