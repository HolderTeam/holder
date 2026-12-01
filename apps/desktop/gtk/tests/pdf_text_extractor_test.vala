using HolderLinux;

private File make_pdf(string path, string[] pages) {
    var surface = new Cairo.PdfSurface(path, 260, 200);
    var cr = new Cairo.Context(surface);
    for (int index = 0; index < pages.length; index++) {
        if (pages[index] == "") {
            var scan = new Cairo.ImageSurface(Cairo.Format.RGB24, 2, 2);
            cr.set_source_surface(scan, 10, 10);
            cr.paint();
        } else {
            cr.set_source_rgb(0, 0, 0);
            cr.set_font_size(16);
            cr.move_to(10, 40);
            cr.show_text(pages[index]);
        }
        cr.show_page();
    }
    surface.finish();
    assert(surface.status() == Cairo.Status.SUCCESS);
    return File.new_for_path(path);
}

private PdfText extract(File file, Cancellable? cancellable = null) throws Error {
    var loop = new MainLoop();
    PdfText? text = null;
    Error? failure = null;
    PdfTextExtractor.extract.begin(file, cancellable, (source, result) => {
        try {
            text = PdfTextExtractor.extract.end(result);
        } catch (Error error) {
            failure = error;
        }
        loop.quit();
    });
    loop.run();
    if (failure != null) throw (!) failure;
    return (!) text;
}

private void test_page_text() {
    try {
        var dir = DirUtils.make_tmp("holder-pdf-text-XXXXXX");
        var path = Path.build_filename(dir, "café.pdf");
        try {
            var file = make_pdf(path, {"Résumé", "Phrase on page two", "", "Page four"});
            var result = extract(file);
            assert(result.poppler_version == Poppler.get_version());
            assert_cmpint(result.pages.length, CompareOperator.EQ, 4);
            assert_cmpstr(result.pages[0], CompareOperator.EQ, "Résumé");
            assert_cmpstr(result.pages[1], CompareOperator.EQ, "Phrase on page two");
            assert_cmpstr(result.pages[2], CompareOperator.EQ, "");
            assert_cmpstr(result.pages[3], CompareOperator.EQ, "Page four");
        } finally {
            FileUtils.remove(path);
            DirUtils.remove(dir);
        }
    } catch (Error error) {
        Test.fail_printf("%s", error.message);
    }
}

private void test_invalid_pdf() {
    try {
        FileIOStream stream;
        var file = File.new_tmp("holder-invalid-pdf-XXXXXX", out stream);
        try {
            stream.close();
            extract(file);
            Test.fail();
        } catch (Poppler.Error error) {
            // Poppler rejected the input.
        } finally {
            FileUtils.remove(file.get_path());
        }
    } catch (Error error) {
        Test.fail_printf("%s", error.message);
    }
}

private void test_cancelled() {
    var cancellable = new Cancellable();
    cancellable.cancel();
    try {
        extract(File.new_for_path("unused.pdf"), cancellable);
        Test.fail();
    } catch (IOError.CANCELLED error) {
        // Cancellation was propagated from the worker to the caller.
    } catch (Error error) {
        Test.fail_printf("%s", error.message);
    }
}

public int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/pdf_text/page_text", test_page_text);
    Test.add_func("/pdf_text/invalid_pdf", test_invalid_pdf);
    Test.add_func("/pdf_text/cancelled", test_cancelled);
    return Test.run();
}
