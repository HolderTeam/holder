namespace HolderLinux {

public class CardAttachment : Object {
    public string card_id { get; construct; }
    public ProjectResource resource { get; construct; }
    public ResourceAsset asset { get; construct; }
    public string? title { get; set; }

    public CardAttachment(string card_id, ProjectResource resource, ResourceAsset asset) {
        Object(card_id: card_id, resource: resource, asset: asset);
    }
}

public class AssetPreviewController : Object {
    private uint refresh_serial = 0;

    public signal void attachments_loaded(Gee.ArrayList<CardAttachment> attachments);
    public signal void project_resources_loaded(string project_id,
                                                Gee.ArrayList<ProjectResource> resources);
    public signal void load_failed(string message);

    public async void refresh_card_attachments(IHolderApi? api,
                                               string? project_id,
                                               string? card_id) {
        var serial = ++refresh_serial;
        if (api == null || project_id == null || card_id == null) {
            attachments_loaded(new Gee.ArrayList<CardAttachment>());
            return;
        }
        try {
            var links = yield api.list_card_links(project_id, card_id);
            var resources = yield api.list_resources(project_id);
            if (serial != refresh_serial) return;
            var attachments = resolve_attachments(card_id, links, resources);
            var titles_api = api as IAttachmentTitleApi;
            if (titles_api != null && attachments.any_match((item) => item.asset.media_type == "application/pdf")) {
                try {
                    var titles = yield titles_api.list_attachment_titles(project_id, card_id);
                    foreach (var attachment in attachments)
                        attachment.title = titles.get(attachment.asset.asset_id);
                } catch (Error e) {
                    debug("Could not read attachment titles: %s", e.message);
                }
            }
            if (serial != refresh_serial) {
                return;
            }
            project_resources_loaded(project_id, resources);
            attachments_loaded(attachments);
        } catch (Error e) {
            if (serial == refresh_serial) {
                load_failed(e.message);
            }
        }
    }

    public static Gee.ArrayList<CardAttachment> resolve_attachments(
        string card_id,
        Gee.ArrayList<CardLink> links,
        Gee.ArrayList<ProjectResource> resources
    ) {
        var resource_by_id = new Gee.HashMap<string, ProjectResource>();
        foreach (var resource in resources) {
            resource_by_id.set(resource.resource_id, resource);
        }
        var attachments = new Gee.ArrayList<CardAttachment>();
        foreach (var link in links) {
            if (link.to_type != "resource" || link.kind != "attachment") {
                continue;
            }
            var resource = resource_by_id.get(link.to_card_id);
            if (resource == null) {
                continue;
            }
            foreach (var asset in resource.assets) {
                attachments.add(new CardAttachment(card_id, resource, asset));
            }
        }
        attachments.sort((left, right) => {
            return strcmp(left.asset.original_filename.down(), right.asset.original_filename.down());
        });
        return attachments;
    }

    public static string import_completion_message(AssetImportJob job) {
        if (job.duplicate_reused && !job.link_created) {
            return "Already attached — existing Asset reused.";
        }
        if (job.duplicate_reused) {
            return "Existing Asset attached to this Card.";
        }
        return "Asset imported and attached to this Card.";
    }
}

}
