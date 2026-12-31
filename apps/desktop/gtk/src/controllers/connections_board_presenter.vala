namespace HolderLinux {

public class ConnectionsBoardCanvasSize : Object {
    public int width { get; construct; }
    public int height { get; construct; }

    public ConnectionsBoardCanvasSize(int width, int height) {
        Object(width: width, height: height);
    }
}

public class ConnectionsBoardPresenter : Object {
    public const int NODE_WIDTH = 220;
    public const int NODE_HEIGHT = 76;
    public const int PADDING = 48;
    public const int MIN_WIDTH = 900;
    public const int MIN_HEIGHT = 240;
    public const int BOTTOM_PADDING = 16;

    private ConnectionsController controller;

    public ConnectionsBoardPresenter(ConnectionsController controller) {
        this.controller = controller;
    }

    public string relations_title(Project? selected_project,
                                  CardSummary? selected_card) {
        if (selected_card != null) {
            return controller.ellipsize_title(selected_card.title);
        }
        if (selected_project != null) {
            return controller.ellipsize_title(selected_project.label);
        }
        return "Relations";
    }

    public bool add_link_enabled(bool api_available,
                                 CardSummary? selected_card,
                                 Gee.List<CardSummary> cards) {
        var has_target = controller.has_graph_link_targets(selected_card, cards);
        return api_available && selected_card != null && has_target;
    }

    public ConnectionsBoardCanvasSize canvas_size(Gee.List<ConnectionsBoardNode> nodes) {
        int required_w = MIN_WIDTH;
        int required_h = controller.target_board_height_for_count(nodes.size);
        int content_bottom = 0;
        foreach (var node in nodes) {
            required_w = int.max(required_w, node.x + NODE_WIDTH + PADDING);
            content_bottom = int.max(content_bottom, node.y + NODE_HEIGHT);
        }
        if (nodes.size > 0) {
            // Trim only the trailing space under the last node; keep node spacing/layout untouched.
            required_h = int.max(MIN_HEIGHT, content_bottom + BOTTOM_PADDING);
        }
        return new ConnectionsBoardCanvasSize(required_w, required_h);
    }
}

}
