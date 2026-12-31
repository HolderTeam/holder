private void test_the_web_page_of_a_repository() {
    string[,] cases = {
        { "git@github.com:HolderTeam/family-notes.git", "https://github.com/HolderTeam/family-notes" },
        { " https://git.example.com/team/cards.git ", "https://git.example.com/team/cards" },
        { "ssh://git@git.example.com/team/cards.git", "https://git.example.com/team/cards" },
        { "ssh://git.example.com/team/cards", "https://git.example.com/team/cards" },
        { "git@github.com", "" },
        { "ssh://git@git.example.com", "" },
        { "/srv/git/cards.git", "" },
        { "", "" }
    };
    for (var i = 0; i < cases.length[0]; i++) {
        assert(HolderLinux.GitSyncPresenter.web_url_from_remote(cases[i, 0]) == cases[i, 1]);
    }
}

private void test_which_statuses_are_failures() {
    foreach (var bad in new string[] { "push_failed", "auth_error", "access_denied", "conflict" }) {
        assert(HolderLinux.GitSyncPresenter.is_failed_status(bad));
    }
    foreach (var good in new string[] { "", "pushed", "up_to_date" }) {
        assert(!HolderLinux.GitSyncPresenter.is_failed_status(good));
    }
}

public int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/holder/git-sync-presenter/web-page", test_the_web_page_of_a_repository);
    Test.add_func("/holder/git-sync-presenter/failed-status", test_which_statuses_are_failures);

    return Test.run();
}
