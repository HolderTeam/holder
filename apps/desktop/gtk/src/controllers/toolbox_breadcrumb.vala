namespace HolderLinux {

internal class ToolboxBreadcrumbController : Object {
    public delegate void ShowToolHelpFunc(string tool_id);

    private SelectionIntentOrchestrator selection_intent_orchestrator;

    public ToolboxBreadcrumbController(SelectionIntentOrchestrator selection_intent_orchestrator) {
        this.selection_intent_orchestrator = selection_intent_orchestrator;
    }

    public async void navigate(string tool_id,
                               int segment_index,
                               string? project_id,
                               ShowToolHelpFunc show_tool_help) {
        if (segment_index == 0) {
            show_tool_help(tool_id);
        } else if (segment_index == 1 && project_id != null && project_id.strip().length > 0) {
            yield selection_intent_orchestrator.select_project_with_transition(project_id);
        }
    }
}

}
