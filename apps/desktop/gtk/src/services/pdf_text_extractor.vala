namespace HolderLinux {

internal class PdfText : Object {
    public string poppler_version { get; private set; }

    // Index zero corresponds to page one. Keep empty pages so later pages retain
    // their original numbers.
    public string[] pages { get; private set; }

    public PdfText(string poppler_version, owned string[] pages) {
        this.poppler_version = poppler_version;
        this.pages = (owned) pages;
    }
}

internal class PdfTextExtractor : Object {
    public static async PdfText extract(File file, Cancellable? cancellable = null) throws Error {
        var task = new Task(file, cancellable, (source, result) => {
            extract.callback();
        });
        task.run_in_thread(extract_on_worker);
        yield;
        Value result;
        task.propagate_value(out result);
        return (PdfText) result.get_object();
    }

    private static void extract_on_worker(Task task, Object source, void* data, Cancellable? cancellable) {
        try {
            if (cancellable != null) cancellable.set_error_if_cancelled();
            var document = new Poppler.Document.from_gfile((File) source, null, cancellable);
            int count = document.get_n_pages();
            if (count <= 0) throw new IOError.INVALID_DATA("The PDF has no pages.");

            var pages = new string[count];
            for (int index = 0; index < count; index++) {
                if (cancellable != null) cancellable.set_error_if_cancelled();
                var page = document.get_page(index);
                if (page == null) {
                    throw new IOError.INVALID_DATA("Could not read PDF page %d.".printf(index + 1));
                }
                pages[index] = page.get_text() ?? "";
            }
            Value result = Value(typeof(PdfText));
            result.take_object(new PdfText(Poppler.get_version(), (owned) pages));
            task.return_value(result);
        } catch (Error error) {
            task.return_error((owned) error);
        }
    }
}

}
