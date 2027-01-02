package team.holder.android.ui.screens

import team.holder.android.HolderProject
import team.holder.android.contract.ConflictException
import team.holder.android.contract.InvalidArgumentException

const val USE_MY_HOME_LABEL = "I already use Holder, import my existing data"

const val USE_MY_HOME_HELP =
    "On your other device, make sure Home syncs. Then open Home's recovery key, choose a password, and send yourself " +
        "the file. Choose that file here and type its password. Only use one you made yourself: it becomes this phone's Home, " +
        "and anything you've written in the Home here moves into it."

const val HOME_IS_HERE = "Your Home is here. Your other projects are on their way."

/** Whether to offer it beside the projects: only on a phone where nothing was made yet. Settings
 * offers it at any time. */
fun offersMyHome(projects: List<HolderProject>, homeCardCount: Int?): Boolean {
    val home = projects.singleOrNull() ?: return false
    return home.isHome && home.gitRemoteUrl.isNullOrBlank() && homeCardCount != null && homeCardCount <= 1
}

/** The file names no server, so there is nothing to fetch and this Home can't be shared by two devices. */
class HomeDoesNotSyncException : Exception()

/** Why an imported Home couldn't become this phone's. */
fun homeNotUsedText(error: Throwable): String = when (error) {
    is ConflictException ->
        // Core says why, and names the file when one is in the way.
        "Holder couldn't merge this phone's own Home into that one, so nothing was changed.\n\nThe reason: " +
            "${error.message.orEmpty().removePrefix("conflict: ")}."
    is HomeDoesNotSyncException ->
        "Nothing was imported, because that file is for a project that doesn't sync yet. On your other device, set up " +
            "syncing for Home, then make a new recovery file and choose that one here."
    is InvalidArgumentException ->
        "That file is for an ordinary project, not for your Home. The project is on this phone now."
    else -> "Your Home is here, but Holder couldn't switch to it yet: ${error.message}\n\nChoose the file again to try once more."
}
