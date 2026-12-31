namespace HolderLinux {

// Somebody looking at one of a project's places, with a card still open behind it. The card can be
// loaded again meanwhile, after a sync or a card moved to Trash, and that must not end the visit.
// Choosing a card or another project does.
internal class PlaceVisit : Object {
    private string? project_id = null;
    private string? card_id = null;
    private bool card_chosen = false;

    public void begin(string? project_id, string? card_id) {
        this.project_id = project_id;
        this.card_id = card_id;
        card_chosen = false;
    }

    // Even the card that is open behind the place.
    public void choose_card() {
        card_chosen = true;
    }

    public bool is_of(string? project_id) {
        return project_id == this.project_id;
    }

    // Whether what was loaded is to be shown instead of the place.
    public bool ends_with(string? project_id, string? card_id) {
        if (card_chosen || project_id != this.project_id) return true;
        if (card_id != null && card_id != this.card_id) return true;
        this.card_id = card_id;
        return false;
    }
}

}
