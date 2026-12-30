namespace HolderLinux {

public interface IRecoveryService : Object {
    public abstract string build_safe_filename(string project_name);
    public abstract void save_payload_to_path(string path, string payload) throws Error;
    public abstract string load_payload_from_path(string path) throws Error;
}

public class RecoveryService : Object, IRecoveryService {
    public string build_safe_filename(string project_name) {
        return "%s-recovery.holder".printf(project_name.replace(" ", "-"));
    }

    public void save_payload_to_path(string path, string payload) throws Error {
        if (path.strip().length == 0) {
            throw new IOError.FAILED("Please choose a local filesystem path.");
        }
        if (payload.strip().length == 0) {
            throw new IOError.FAILED("Empty recovery token payload.");
        }

        try {
            FileUtils.set_contents(path, payload);
        } catch (FileError e) {
            throw new IOError.FAILED(e.message);
        }
    }

    public string load_payload_from_path(string path) throws Error {
        if (path.strip().length == 0) {
            throw new IOError.FAILED("Please choose a local filesystem path.");
        }

        string payload;
        try {
            FileUtils.get_contents(path, out payload);
        } catch (FileError e) {
            throw new IOError.FAILED(e.message);
        }

        if (payload.strip().length == 0) {
            throw new IOError.FAILED("Selected file is empty.");
        }

        return payload;
    }
}

}
