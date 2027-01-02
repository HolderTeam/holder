namespace HolderLinux {

// How wide the panels beside the card are. Zero for one that is closed.
internal struct SidePanels {
    // The preview above Card Details in one column, as there isn't room for both side by side.
    public bool stacked;
    public int details;
    public int preview;
    public int ai;

    // The column, or two, between the card and the Intelligence panel.
    public int beside_card() {
        return stacked ? int.max(details, preview) : details + preview;
    }
}

internal class WorkspaceLayout : Object { // LCOV_EXCL_LINE: declaration-only coverage artifact
    private const double DEFAULT_TERMINAL_FRACTION = 0.4;
    private const int MIN_AI_PANEL_WIDTH = 360;
    private const int MAX_AI_PANEL_WIDTH = 720;
    private const double DEFAULT_AI_PANEL_FRACTION = 0.38;
    private const int MIN_ASSET_PREVIEW_WIDTH = 300;
    private const int MAX_ASSET_PREVIEW_WIDTH = 900;
    private const double DEFAULT_ASSET_PREVIEW_FRACTION = 0.34;
    private const int MIN_CARD_DETAILS_WIDTH = 280;
    private const int MAX_CARD_DETAILS_WIDTH = 600;
    private const int DEFAULT_CARD_DETAILS_WIDTH = 320;
    private const int COMFORTABLE_CARD_WIDTH = 400;
    // For a project's place, and for the card under it.
    private const int MIN_STACKED_HEIGHT = 220;

    // With large text, [card_least] can be more than the usual height.
    public static bool place_and_card_fit(int height, int card_least = 0) {
        return height >= MIN_STACKED_HEIGHT + int.max(MIN_STACKED_HEIGHT, card_least);
    }

    public static int place_height(int height, double share) {
        return ((int) (height * share)).clamp(MIN_STACKED_HEIGHT, int.max(MIN_STACKED_HEIGHT, height - MIN_STACKED_HEIGHT));
    }

    public static int clamp_ai_panel_width(int width) {
        if (width < MIN_AI_PANEL_WIDTH) {
            return MIN_AI_PANEL_WIDTH;
        }
        if (width > MAX_AI_PANEL_WIDTH) {
            return MAX_AI_PANEL_WIDTH;
        }
        return width;
    }

    public static int default_ai_panel_width(int split_width) {
        var width = (int) ((double) split_width * DEFAULT_AI_PANEL_FRACTION);
        return clamp_ai_panel_width(width);
    }

    public static int clamp_asset_preview_width(int width) {
        if (width < MIN_ASSET_PREVIEW_WIDTH) return MIN_ASSET_PREVIEW_WIDTH;
        if (width > MAX_ASSET_PREVIEW_WIDTH) return MAX_ASSET_PREVIEW_WIDTH;
        return width;
    }

    public static int default_asset_preview_width(int split_width) {
        return clamp_asset_preview_width((int) ((double) split_width * DEFAULT_ASSET_PREVIEW_FRACTION));
    }

    // Fits the open panels in [available]. Each gets the width it wants while the card keeps a
    // comfortable one. After that the panels shrink, the preview and Card Details share a column,
    // and then the card gives way down to [card_least], so opening one panel never hides another.
    public static SidePanels plan_side_panels(int available, int card_least, int details, int preview, int ai) {
        SidePanels plan = { false, details, preview, ai };
        var least_details = details > 0 ? MIN_CARD_DETAILS_WIDTH : 0;
        var least_preview = preview > 0 ? MIN_ASSET_PREVIEW_WIDTH : 0;
        var least_ai = ai > 0 ? MIN_AI_PANEL_WIDTH : 0;
        var room = available - int.max(card_least, COMFORTABLE_CARD_WIDTH);
        if (details > 0 && preview > 0 && least_details + least_preview + least_ai > room) {
            plan.stacked = true;
            var column = int.max(MIN_ASSET_PREVIEW_WIDTH, details);
            var over = column + ai - room;
            take(ref plan.ai, least_ai, ref over);
            take(ref column, MIN_ASSET_PREVIEW_WIDTH, ref over);
            plan.details = plan.preview = column;
        } else {
            var over = details + preview + ai - room;
            take(ref plan.preview, least_preview, ref over);
            take(ref plan.ai, least_ai, ref over);
            take(ref plan.details, least_details, ref over);
        }
        // Too narrow even so: they share what there is.
        var most = int.max(0, available - card_least);
        var needed = plan.beside_card() + plan.ai;
        if (needed > most) {
            plan.details = plan.details * most / needed;
            plan.preview = plan.preview * most / needed;
            plan.ai = plan.ai * most / needed;
        }
        return plan;
    }

    private static void take(ref int width, int least, ref int over) {
        var taken = int.max(0, int.min(over, width - least));
        width -= taken;
        over -= taken;
    }

    public static int clamp_card_details_width(int width) {
        return width.clamp(MIN_CARD_DETAILS_WIDTH, MAX_CARD_DETAILS_WIDTH);
    }

    public static int default_card_details_width() {
        return DEFAULT_CARD_DETAILS_WIDTH;
    }

    public static int initial_terminal_position(int paned_height, int min_top, int max_top) {
        var target_top = (int) ((double) paned_height * (1.0 - DEFAULT_TERMINAL_FRACTION));
        return clamp_position(target_top, min_top, max_top);
    }

    private static int clamp_position(int position, int minimum, int maximum) {
        var max_position = maximum;
        if (max_position < minimum) {
            max_position = minimum;
        }
        if (position < minimum) {
            return minimum;
        }
        if (position > max_position) {
            return max_position;
        }
        return position;
    }
}

}
