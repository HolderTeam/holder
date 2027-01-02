namespace HolderLinux {

public class ApiParsersCards { // LCOV_EXCL_LINE: declaration-only coverage artifact
    internal static CardReferenceResolution parse_card_reference(Json.Object root) throws Error {
        var data_node = root.get_member("data");
        if (data_node == null || data_node.get_node_type() != Json.NodeType.OBJECT) {
            throw new ApiError.PROTOCOL("Missing card reference data");
        }
        var data = data_node.get_object();
        var candidates = new Gee.ArrayList<CardReferenceCandidate>();
        switch (data.get_string_member_with_default("status", "")) {
            case "not_found":
                return new CardReferenceResolution(candidates);
            case "resolved":
                candidates.add(parse_reference_candidate(data.get_member("card")));
                return new CardReferenceResolution(candidates);
            case "ambiguous":
                var match_kind = data.get_string_member_with_default("match_kind", "");
                candidates = parse_reference_candidates(data.get_member("candidates"));
                if (match_kind.length == 0 || candidates.size < 2) {
                    throw new ApiError.PROTOCOL("Missing ambiguous card reference candidates");
                }
                return new CardReferenceResolution(candidates, match_kind);
            default:
                throw new ApiError.PROTOCOL("Unknown card reference status");
        }
    }

    internal static CardReferenceCandidatePage parse_card_reference_page(Json.Object root) throws Error {
        var data_node = root.get_member("data");
        if (data_node == null || data_node.get_node_type() != Json.NodeType.OBJECT) {
            throw new ApiError.PROTOCOL("Missing card reference page");
        }
        var data = data_node.get_object();
        var candidates = parse_reference_candidates(data.get_member("candidates"));
        var next_offset = data.get_int_member_with_default("next_offset", 0);
        if (next_offset < 0 || next_offset > int.MAX) {
            throw new ApiError.PROTOCOL("Invalid card reference page offset");
        }
        return new CardReferenceCandidatePage(candidates, (int) next_offset);
    }

    private static Gee.ArrayList<CardReferenceCandidate> parse_reference_candidates(Json.Node? node) throws Error {
        if (node == null || node.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PROTOCOL("Missing card reference candidates");
        }
        var candidates = new Gee.ArrayList<CardReferenceCandidate>();
        var items = node.get_array();
        for (uint i = 0; i < items.get_length(); i++) {
            candidates.add(parse_reference_candidate(items.get_element(i)));
        }
        return candidates;
    }

    private static CardReferenceCandidate parse_reference_candidate(Json.Node? node) throws Error {
        if (node == null || node.get_node_type() != Json.NodeType.OBJECT) {
            throw new ApiError.PROTOCOL("Missing card reference candidate");
        }
        var card = node.get_object();
        var card_id = card.get_string_member_with_default("card_id", "");
        if (card_id.length == 0) {
            throw new ApiError.PROTOCOL("Missing card reference candidate ID");
        }
        return new CardReferenceCandidate(card_id, card.get_string_member_with_default("title", ""));
    }

    public static AssignmentUndo parse_assignment_undo(Json.Object root) throws Error {
        var data = root.get_object_member("data");
        if (data == null || !data.has_member("changes") || !data.has_member("preview"))
            throw new ApiError.PROTOCOL("Missing undo result");
        AssignmentUndoChange[] changes = {};
        var items = data.get_array_member("changes");
        for (uint i = 0; i < items.get_length(); i++) {
            var item = items.get_object_element(i);
            changes += new AssignmentUndoChange(
                item.get_string_member("commit_oid"), item.get_string_member("status"),
                item.get_string_member("title"), item.get_string_member("value"),
                item.get_string_member_with_default("target_title", "")
            );
        }
        return new AssignmentUndo(data.get_string_member("preview"), data.get_string_member("head_oid"), changes);
    }

    public static AssignmentPermission? parse_assignment_permission(Json.Object root, bool optional = false,
                                                                   AssignmentKind kind = AssignmentKind.TAGS) throws Error {
        var rows = root.get_array_member("data");
        if (optional && rows != null && rows.get_length() == 0) return null;
        if (rows == null || rows.get_length() != 1) throw new ApiError.PROTOCOL("Missing assignment");
        var row = rows.get_object_element(0);
        var grant = new AssignmentPermission();
        grant.kind = kind;
        grant.assignment_id = row.get_string_member("assignment_id");
        grant.project_id = row.get_string_member("project_id");
        grant.project_name = row.get_string_member("project_name");
        grant.runner_id = row.get_string_member("runner_id");
        grant.model = row.get_string_member("model");
        grant.account = row.get_string_member("account");
        grant.status = row.get_string_member("status");
        grant.confirmation = row.get_string_member("confirmation");
        grant.expires_at = row.get_int_member("expires_at");
        grant.max_calls = (int) row.get_int_member("max_calls");
        grant.max_changes = (int) row.get_int_member("max_changes");
        grant.calls = (int) row.get_int_member("calls");
        grant.changed = (int) row.get_int_member("changed");
        grant.processed = (int) row.get_int_member("processed");
        var cards = row.get_array_member("card_ids");
        string[] ids = {};
        for (uint i = 0; i < cards.get_length(); i++) ids += cards.get_string_element(i);
        grant.card_ids = ids;
        bool summary = grant.summaries();
        if (ids.length == 0 || ids.length > (summary ? 8 : 16))
            throw new ApiError.PROTOCOL("Invalid assignment size");
        string[] skipped = {};
        var skipped_node = row.get_member("too_long_card_ids");
        if (skipped_node == null || skipped_node.get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PROTOCOL("Invalid skipped assignment sources");
        var long_ids = skipped_node.get_array();
        for (uint i = 0; i < long_ids.get_length(); i++) {
            var element = long_ids.get_element(i);
            if (element.get_value_type() != typeof(string))
                throw new ApiError.PROTOCOL("Invalid skipped assignment ID");
            var id = element.get_string();
            if (!(id in ids) || id in skipped)
                throw new ApiError.PROTOCOL("Invalid skipped assignment source");
            skipped += id;
        }
        int eligible = ids.length - skipped.length;
        if (grant.max_calls != eligible || grant.max_changes != int.min(12, eligible))
            throw new ApiError.PROTOCOL("Invalid assignment limits");
        grant.too_long_card_ids = skipped;
        if (kind != AssignmentKind.TAGS) {
            grant.target_id = ApiParsersCommon.string_member_or_empty(row, summary ? "parent_id" : "target_id");
            grant.target_title = ApiParsersCommon.string_member_or_empty(row, summary ? "parent_title" : "target_title");
            var titles = row.has_member("source_titles") ? row.get_array_member("source_titles") : null;
            if (grant.target_id == "" || grant.target_title.strip() == "" || titles == null ||
                titles.get_length() != ids.length || grant.target_id in ids)
                throw new ApiError.PROTOCOL("Invalid assignment destination");
            string[] sources = {};
            for (uint i = 0; i < titles.get_length(); i++) sources += titles.get_string_element(i);
            grant.source_titles = sources;
            return grant;
        }
        var tags = row.get_array_member("tags");
        string[] names = {};
        for (uint i = 0; i < tags.get_length(); i++) names += tags.get_string_element(i);
        grant.tags = names;
        return grant;
    }

    public static AssignmentPage parse_assignment_page(Json.Object root) throws Error {
        if (!root.has_member("data") || !root.has_member("next_cursor"))
            throw new ApiError.PROTOCOL("Missing assignment history");
        AssistantAssignment[] entries = {};
        var data = root.get_array_member("data");
        for (uint i = 0; i < data.get_length(); i++) {
            var entry = data.get_object_element(i);
            AssignmentChange[] changes = {};
            var items = entry.get_array_member("changes");
            for (uint j = 0; j < items.get_length(); j++) {
                var item = items.get_object_element(j);
                changes += new AssignmentChange(
                    item.get_string_member("kind"), item.get_string_member("card_id"),
                    item.get_string_member("target_id"), item.get_string_member("status"),
                    item.get_string_member("commit_oid"), item.get_string_member("undo_status"),
                    item.get_string_member("undo_oid"), ApiParsersCommon.string_member_or_empty(item, "source_id")
                );
            }
            entries += new AssistantAssignment(
                entry.get_string_member("assignment_id"), entry.get_string_member("assistant"),
                entry.get_string_member("approved_by"), entry.get_int_member("approved_at"), changes
            );
            entries[entries.length - 1].delegation_status = entry.get_string_member_with_default("delegation_status", "");
        }
        return new AssignmentPage(entries, root.get_string_member("next_cursor"));
    }

    public static HistoryAuthorClaim parse_author_claim(Json.Object item) {
        var claim = new HistoryAuthorClaim();
        claim.claim_id = item.get_string_member("claim_id");
        claim.identity_id = item.get_object_member("subject").get_string_member("object_id");
        claim.asserted_by = ApiParsersCommon.string_member_or_empty(item, "asserted_by");
        claim.corrects = ApiParsersCommon.string_member_or_empty(item, "corrects");
        if (item.has_member("source") && !item.get_null_member("source")) {
            var source = item.get_object_member("source");
            claim.source = source.get_string_member("object_type") + " " + source.get_string_member("object_id");
        }
        if (item.has_member("validity") && !item.get_null_member("validity")) {
            var period = item.get_object_member("validity");
            if (period.get_string_member("kind") == "until")
                claim.valid_until = period.get_int_member("valid_until");
            else {
                claim.valid_from = period.get_int_member("valid_from");
                var duration = ApiParsersCommon.nullable_int_member_or_null(period, "duration_seconds");
                if (duration != null) claim.valid_until = (!) claim.valid_from + (!) duration;
            }
        }
        return claim;
    }

    public static void add_recent_contributions(HistoryAuthorEvidence evidence, Json.Object data) {
        evidence.partial_directory = ApiParsersCommon.string_member_or_empty(data, "next_cursor") != "";
        var groups = data.get_array_member("items");
        for (uint i = 0; i < groups.get_length(); i++) {
            var group = groups.get_object_element(i);
            if (group.get_string_member("state") != "resolved") continue;
            foreach (var claim in evidence.claims) {
                if (group.get_string_member("identity_id") != claim.identity_id) continue;
                claim.display_name = ApiParsersCommon.string_member_or_empty(group, "display_name");
                claim.commit_count = group.get_int_member("commit_count");
                var authors = group.get_array_member("authors");
                string[] pairs = {};
                for (uint j = 0; j < authors.get_length(); j++) {
                    var pair = authors.get_object_element(j);
                    pairs += "%s <%s>".printf(pair.get_string_member("name"), pair.get_string_member("email"));
                }
                claim.authors = pairs;
            }
        }
    }

    private static HistoryAttribution? history_attribution(Json.Object item) {
        if (!item.has_member("attribution") ||
                item.get_member("attribution").get_node_type() != Json.NodeType.OBJECT) return null;
        var match = item.get_object_member("attribution");
        return new HistoryAttribution(
            ApiParsersCommon.string_member_or_empty(match, "state"),
            ApiParsersCommon.string_member_or_empty(match, "identity_id"),
            ApiParsersCommon.string_member_or_empty(match, "display_name")
        );
    }

    public static ProjectHistoryPage parse_project_history_page(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for project history response");
        }
        var data = root.get_object_member("data");
        ProjectHistoryActivity[] activities = {};
        var array = data.get_array_member("activities");
        for (uint i = 0; i < array.get_length(); i++) {
            var item = array.get_object_element(i);
            string[] parents = {};
            var parent_array = item.get_array_member("parent_oids");
            for (uint j = 0; j < parent_array.get_length(); j++) parents += parent_array.get_string_element(j);
            var author = item.get_object_member("author");
            ProjectHistoryAffectedObject[] affected = {};
            var affected_array = item.get_array_member("affected_objects");
            for (uint j = 0; j < affected_array.get_length(); j++) {
                var object = affected_array.get_object_element(j);
                ProjectHistoryAffectedPath[] paths = {};
                if (object.has_member("items")) {
                    var items_array = object.get_array_member("items");
                    for (uint k = 0; k < items_array.get_length(); k++) {
                        var path = items_array.get_object_element(k);
                        paths += new ProjectHistoryAffectedPath(
                            path.get_string_member("path"),
                            ApiParsersCommon.nullable_string_member_or_null(path, "title"),
                            ApiParsersCommon.nullable_string_member_or_null(path, "detail")
                        );
                    }
                } else {
                    var paths_array = object.get_array_member("paths");
                    for (uint k = 0; k < paths_array.get_length(); k++) {
                        paths += new ProjectHistoryAffectedPath(paths_array.get_string_element(k));
                    }
                }
                affected += new ProjectHistoryAffectedObject(object.get_string_member("kind"), paths);
            }
            var activity = new ProjectHistoryActivity(
                item.get_string_member("oid"), parents,
                ApiParsersCommon.string_member_or_empty(author, "name"),
                ApiParsersCommon.string_member_or_empty(author, "email"),
                item.get_int_member("committed_at"), item.get_string_member("message"),
                affected, item.get_boolean_member("is_merge")
            );
            activity.attribution = history_attribution(author);
            if (item.has_member("authored_at")) activity.authored_at = item.get_int_member("authored_at");
            activity.author_username = ApiParsersCommon.string_member_or_empty(author, "username");
            activities += activity;
        }
        return new ProjectHistoryPage(
            ApiParsersCommon.nullable_string_member_or_null(data, "head_oid"), activities,
            ApiParsersCommon.nullable_string_member_or_null(data, "next_cursor"),
            data.has_member("scan_limited") && data.get_boolean_member("scan_limited")
        );
    }

    private static CardHistoryVersion parse_history_version(Json.Object item) {
        return new CardHistoryVersion(
            item.get_boolean_member("exists"),
            ApiParsersCommon.string_member_or_empty(item, "oid"),
            ApiParsersCommon.string_member_or_empty(item, "title"),
            ApiParsersCommon.string_member_or_empty(item, "body")
        );
    }

    public static CardHistoryPage parse_card_history_page(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for card history response");
        }
        var data = root.get_object_member("data");
        CardHistoryEntry[] entries = {};
        var array = data.get_array_member("entries");
        for (uint i = 0; i < array.get_length(); i++) {
            var item = array.get_object_element(i);
            string[] parents = {};
            var parent_array = item.get_array_member("parent_oids");
            for (uint j = 0; j < parent_array.get_length(); j++) {
                parents += parent_array.get_string_element(j);
            }
            string[] visible_parents = {};
            if (item.has_member("visible_parent_oids")) {
                var visible_parent_array = item.get_array_member("visible_parent_oids");
                for (uint j = 0; j < visible_parent_array.get_length(); j++) {
                    visible_parents += visible_parent_array.get_string_element(j);
                }
            }
            var author = item.get_object_member("author");
            CardHistorySave[] saves = {};
            if (item.has_member("saves")) {
                var saves_array = item.get_array_member("saves");
                for (uint save_index = 0; save_index < saves_array.get_length(); save_index++) {
                    var save = saves_array.get_object_element(save_index);
                    string[] save_parents = {};
                    var save_parent_array = save.get_array_member("parent_oids");
                    for (uint parent_index = 0;
                         parent_index < save_parent_array.get_length(); parent_index++) {
                        save_parents += save_parent_array.get_string_element(parent_index);
                    }
                    saves += new CardHistorySave(
                        save.get_string_member("oid"),
                        save_parents,
                        save.get_int_member("committed_at"),
                        save.has_member("authored_at")
                            ? save.get_int_member("authored_at")
                            : save.get_int_member("committed_at"),
                        ApiParsersCommon.string_member_or_empty(save, "message")
                    ) { attribution = history_attribution(save) };
                }
            } else {
                saves += new CardHistorySave(
                    item.get_string_member("last_oid"), parents, item.get_int_member("ended_at"),
                    item.get_int_member("started_at")
                );
            }
            var entry = new CardHistoryEntry(
                item.get_string_member("first_oid"),
                item.get_string_member("last_oid"),
                parents,
                ApiParsersCommon.string_member_or_empty(author, "name"),
                ApiParsersCommon.string_member_or_empty(author, "email"),
                item.get_int_member("started_at"),
                item.get_int_member("ended_at"),
                item.get_string_member("kind"),
                item.get_string_member("summary"),
                (int) item.get_int_member("commit_count"),
                item.get_boolean_member("is_merge"),
                saves,
                visible_parents
            );
            entry.attribution = history_attribution(author);
            entry.author_username = ApiParsersCommon.string_member_or_empty(author, "username");
            entries += entry;
        }
        return new CardHistoryPage(
            ApiParsersCommon.nullable_string_member_or_null(data, "head_oid"),
            entries,
            ApiParsersCommon.nullable_string_member_or_null(data, "next_cursor"),
            data.has_member("scan_limited") && data.get_boolean_member("scan_limited")
        );
    }

    private static string[] parse_tag_names(Json.Object data, string key) {
        string[] tags = {};
        if (!data.has_member(key)) return tags;
        var items = data.get_array_member(key);
        for (uint i = 0; i < items.get_length(); i++) tags += items.get_string_element(i);
        return tags;
    }

    public static CardHistoryComparison parse_card_history_comparison(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for card history comparison");
        }
        var data = root.get_object_member("data");
        CardHistoryDiffLine[] lines = {};
        var array = data.get_array_member("lines");
        for (uint i = 0; i < array.get_length(); i++) {
            var item = array.get_object_element(i);
            int64? old_line = null;
            int64? new_line = null;
            if (item.get_member("old_line").get_node_type() != Json.NodeType.NULL) {
                old_line = item.get_int_member("old_line");
            }
            if (item.get_member("new_line").get_node_type() != Json.NodeType.NULL) {
                new_line = item.get_int_member("new_line");
            }
            lines += new CardHistoryDiffLine(
                item.get_string_member("origin"), item.get_string_member("text"), old_line, new_line
            );
        }
        var comparison = new CardHistoryComparison(
            parse_history_version(data.get_object_member("before")),
            parse_history_version(data.get_object_member("after")),
            ApiParsersCommon.string_member_or_empty(data, "summary"),
            lines,
            data.has_member("truncated") && data.get_boolean_member("truncated")
        );
        comparison.added_tags = parse_tag_names(data, "added_tags");
        comparison.removed_tags = parse_tag_names(data, "removed_tags");
        return comparison;
    }

    // The epoch second a milestone date names: an instant as it is, and a calendar day at its
    // local midnight, as the calendar shows it.
    public static int64 milestone_date_epoch(Json.Object date) throws Error {
        if (date.has_member("date")) {
            var parts = date.get_string_member("date").split("-");
            if (parts.length != 3) throw new ApiError.PROTOCOL("Invalid milestone date");
            var local = new DateTime.local(
                int.parse(parts[0]), int.parse(parts[1]), int.parse(parts[2]), 0, 0, 0
            );
            if (local == null) throw new ApiError.PROTOCOL("Invalid milestone date");
            return ((!) local).to_unix();
        }
        var instant = new DateTime.from_iso8601(date.get_string_member("datetime"), null);
        if (instant == null) throw new ApiError.PROTOCOL("Invalid milestone datetime");
        return ((!) instant).to_unix();
    }

    // The one date with the role, or null when there is none or more than one.
    private static Json.Object? only_date(Json.Array dates, string role) {
        Json.Object? found = null;
        for (uint i = 0; i < dates.get_length(); i++) {
            var date = dates.get_object_element(i);
            if (date.get_string_member("role") != role) continue;
            if (found != null) return null;
            found = date;
        }
        return found;
    }

    // How often each role appears among a milestone's dates.
    private static uint role_count(Json.Array dates, string role) {
        uint count = 0;
        for (uint i = 0; i < dates.get_length(); i++) {
            if (dates.get_object_element(i).get_string_member("role") == role) count++;
        }
        return count;
    }

    // A milestone as the calendar shows it: by its one start, with its end when it has at most
    // one. Otherwise, as with one made elsewhere with only a due date, by its earliest date whose
    // role it holds once, with no end. Null only when every role repeats.
    public static Milestone? parse_milestone(Json.Object item) throws Error {
        var dates = item.get_array_member("dates");
        var start = only_date(dates, "start");
        var has_span = start != null && role_count(dates, "end") <= 1;
        var shown = start;
        if (shown == null) {
            int64 earliest = 0;
            for (uint i = 0; i < dates.get_length(); i++) {
                var date = dates.get_object_element(i);
                if (role_count(dates, date.get_string_member("role")) != 1) continue;
                var at = milestone_date_epoch(date);
                if (shown == null || at < earliest) {
                    shown = date;
                    earliest = at;
                }
            }
            if (shown == null) return null;
        }
        var end = has_span ? only_date(dates, "end") : null;
        int64? end_at = null;
        if (end != null) end_at = milestone_date_epoch((!) end);
        var milestone = new Milestone(
            item.get_string_member("milestone_id"),
            item.get_string_member("card_id"),
            milestone_date_epoch((!) shown),
            end_at,
            ((!) shown).has_member("date"),
            ApiParsersCommon.nullable_string_member_or_null(item, "kind"),
            ApiParsersCommon.nullable_string_member_or_null(item, "description"),
            item.get_int_member("created_at"),
            item.get_int_member("updated_at"),
            ApiParsersCommon.nullable_string_member_or_null(item, "card_title")
        );
        milestone.project_id = item.get_string_member("project_id");
        milestone.dates_json = Json.to_string(item.get_member("dates"), false);
        milestone.role = ((!) shown).get_string_member("role");
        milestone.has_span = has_span;
        return milestone;
    }

    public static Gee.ArrayList<Milestone> parse_milestones_response(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for milestones response");
        }
        return new Gee.ArrayList<Milestone>.wrap(
            parse_milestones_array(root.get_array_member("data"))
        );
    }

    public static Milestone parse_milestone_response(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for milestone response");
        }
        var milestone = parse_milestone(root.get_object_member("data"));
        if (milestone == null) {
            throw new ApiError.PROTOCOL("The milestone has no date to show");
        }
        return (!) milestone;
    }

    // The calendar for a window, with the milestones that start in it.
    public static ProjectCalendar parse_project_calendar(Json.Object root,
                                                         string project_id,
                                                         int64 from_epoch,
                                                         int64 to_epoch) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for calendar response");
        }
        var data = root.get_object_member("data");
        Milestone[] starting = {};
        foreach (var milestone in parse_milestones_array(data.get_array_member("milestones"))) {
            if (milestone.start_at >= from_epoch && milestone.start_at <= to_epoch) {
                starting += milestone;
            }
        }
        return new ProjectCalendar(
            project_id,
            from_epoch,
            to_epoch,
            starting,
            parse_calendar_card_array(data.get_array_member("created_cards")),
            parse_calendar_card_array(data.get_array_member("updated_cards"))
        );
    }

    private static Milestone[] parse_milestones_array(Json.Array data) throws Error {
        Milestone[] result = {};
        for (uint i = 0; i < data.get_length(); i++) {
            var milestone = parse_milestone(data.get_object_element(i));
            if (milestone != null) result += (!) milestone;
        }
        return result;
    }

    private static CalendarCardActivity[] parse_calendar_card_array(Json.Array data) {
        CalendarCardActivity[] result = {};
        for (uint i = 0; i < data.get_length(); i++) {
            var item = data.get_object_element(i);
            result += new CalendarCardActivity(
                item.get_string_member("card_id"),
                item.get_string_member("title"),
                item.get_int_member("created_at"),
                item.get_int_member("updated_at")
            );
        }
        return result;
    }

    public static Gee.ArrayList<CardSummary> parse_cards(Json.Object root) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for cards response");
        }

        var out_list = new Gee.ArrayList<CardSummary>();
        var page = root.get_object_member("data");
        var data = page.get_array_member("items"); // LCOV_EXCL_BR_LINE: invalid-type branch aborts in json-glib
        for (uint i = 0; i < data.get_length(); i++) { // LCOV_EXCL_BR_LINE: loop overflow branch artifact
            var item = data.get_object_element(i); // LCOV_EXCL_BR_LINE: invalid-type branch aborts in json-glib
            out_list.add(parse_card_summary(item));
        }
        return out_list; // LCOV_EXCL_BR_LINE: return edge branch artifact
    }

    internal static CardSummary parse_card_summary(Json.Object item) {
        return new CardSummary(
            item.get_string_member("card_id"),
            item.get_string_member("project_id"),
            item.get_string_member("title"),
            item.has_member("rel_path") ? item.get_string_member("rel_path") : "",
            item.has_member("sort_key") ? item.get_double_member("sort_key") : 0.0,
            ApiParsersCommon.nullable_string_member_or_null(item, "parent_card_id"),
            item.has_member("created_at") ? item.get_int_member("created_at") : 0,
            item.has_member("updated_at") ? item.get_int_member("updated_at") : 0
        );
    }

    public static CardDetail parse_card_detail(Json.Object root) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for card response");
        }

        return parse_card_detail_data(root.get_object_member("data"));
    }

    internal static CardDetail parse_card_detail_data(Json.Object data) {
        var tags = string_array_member(data, "tags");
        var removable_tags = string_array_member(data, "removable_tags");
        CardTagOccurrence[] tag_occurrences = {};
        if (data.has_member("tag_occurrences")) {
            var occurrence_data = data.get_array_member("tag_occurrences");
            for (uint i = 0; i < occurrence_data.get_length(); i++) {
                var item = occurrence_data.get_object_element(i);
                tag_occurrences += new CardTagOccurrence(
                    item.get_string_member("tag"),
                    (int) item.get_int_member("byte_start"),
                    (int) item.get_int_member("byte_end")
                );
            }
        }
        var card = new CardDetail( // LCOV_EXCL_BR_LINE: ctor edge branch artifact
            data.get_string_member("card_id"),
            data.get_string_member("project_id"),
            data.get_string_member("title"),
            data.get_string_member("content"),
            data.has_member("updated_at") ? data.get_int_member("updated_at") : 0,
            tags,
            tag_occurrences,
            removable_tags
        );
        card.revision = data.get_string_member_with_default("revision", "");
        card.written_by_ai = data.get_boolean_member_with_default("written_by_ai", false);
        return card;
    }

    private static string[] string_array_member(Json.Object data, string name) {
        string[] values = {};
        if (data.has_member(name)) {
            var items = data.get_array_member(name);
            for (uint i = 0; i < items.get_length(); i++) {
                values += items.get_string_element(i);
            }
        }
        return values;
    }

    public static Gee.ArrayList<TagCount> parse_project_tags(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for project tags response");
        }
        var tags = new Gee.ArrayList<TagCount>();
        var data = root.get_array_member("data");
        for (uint i = 0; i < data.get_length(); i++) {
            var item = data.get_object_element(i);
            tags.add(new TagCount(
                item.get_string_member("tag"),
                (int) item.get_int_member("card_count")
            ));
        }
        return tags;
    }

    public static Gee.ArrayList<CardLink> parse_card_links(Json.Object root) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for card links response");
        }

        var out_list = new Gee.ArrayList<CardLink>();
        var data = root.get_array_member("data");
        for (uint i = 0; i < data.get_length(); i++) {
            out_list.add(parse_card_link(data.get_object_element(i))); // LCOV_EXCL_BR_LINE: allocator edge branch artifact
        }
        return out_list; // LCOV_EXCL_BR_LINE: return edge branch artifact
    }

    public static Gee.ArrayList<LinkKindLabels> parse_link_kinds(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for link kinds response");
        }
        var out_list = new Gee.ArrayList<LinkKindLabels>();
        var data = root.get_array_member("data");
        for (uint i = 0; i < data.get_length(); i++) {
            var item = data.get_object_element(i);
            out_list.add(new LinkKindLabels(
                item.get_string_member("kind"),
                item.get_string_member("forward_label"),
                item.get_string_member("reverse_label")
            ));
        }
        return out_list;
    }

    public static CardLink parse_card_link(Json.Object item) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        var link = new CardLink( // LCOV_EXCL_BR_LINE: ctor edge branch artifact
            item.get_string_member("source_id"),
            item.get_string_member("target_id"),
            item.has_member("target_type") ? ApiParsersCommon.string_member_or_empty(item, "target_type") : "card",
            item.has_member("kind") ? ApiParsersCommon.string_member_or_empty(item, "kind") : "ref",
            ApiParsersCommon.nullable_string_member_or_null(item, "label"),
            item.has_member("created_at") ? item.get_int_member("created_at") : 0,
            ApiParsersCommon.string_member_or_empty(item, "source_project_id"),
            ApiParsersCommon.string_member_or_empty(item, "target_project_id")
        );
        if (item.has_member("source_type")) link.source_type = item.get_string_member("source_type");
        return link;
    }

    public static CardMoveResult parse_card_move_result(Json.Object data) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        // The move answers with the moved card; only its place is read here.
        if (!data.has_member("card_id") // LCOV_EXCL_BR_LINE: short-circuit artifact branch
            || !data.has_member("sort_key")) {
            throw new ApiError.PROTOCOL("Missing fields for card move result");
        }

        var parent = ApiParsersCommon.nullable_string_member_or_null(data, "parent_card_id");
        return new CardMoveResult( // LCOV_EXCL_BR_LINE: ctor edge branch artifact
            data.get_string_member("card_id"),
            parent,
            data.get_double_member("sort_key")
        );
    }
}

}
