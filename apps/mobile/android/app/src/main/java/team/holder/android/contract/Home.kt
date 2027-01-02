// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** A device that uses the person's Home. */
data class HomeDevice(
    /** Its ID in Home. */
    val deviceId: String,
    /** What it calls itself. It can be empty. */
    val name: String,
    /** When it was added, in seconds since the Unix epoch. */
    val addedAt: Long,
    /** When it first had Home's cards; null for one that never finished, which may still be able to open Home. */
    val joinedAt: Long? = null,
    /** The fingerprint of its own SSH key, as in SHA256:…, to find it by on a Git server; null when it has none. */
    val sshKey: String? = null,
    /** Whether it's the one asked. */
    val thisDevice: Boolean,
)

/**
 * Where a code would have a device join a Home. Show it on both devices, for the person to compare. That helps
 * against a mistake, not against somebody else's code, which can say anything.
 */
data class HomeToJoin(
    /** Home's Git address. */
    val address: String,
    /** The server in that address, with any port. Show it by itself: the rest can be made to look like another's. */
    val server: String,
    /** Whose it is on GitHub; null for another server. */
    val account: String? = null,
    /** What the device that shows the code calls itself; null when it hasn't said. */
    val computer: String? = null,
    /** The end of Home's ID, in groups of four; null when the code doesn't say. */
    val homeCode: String? = null,
)

/** How joining a Home stands. Without a number, the other device hasn't answered yet. */
data class HomeJoinProgress(
    /** Six digits to show, for the person to type on the other device; null until it has answered. */
    val number: String? = null,
    /** The number was typed, but this device has cards or projects of its own, which would go to that Home. So ask the person whether their other device says that this one can open Home now. A code from somebody else can look right in every other way. Nothing is here yet, and stopping leaves it so. */
    val needsConfirming: Boolean,
    /** Home, once the number was typed, and confirmed if needed. Its cards come with its first sync. */
    val project: Project? = null,
)

/** The home operations of core's C API. Each fails with a [ContractException]. */
object Home {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * List the devices that use the person's Home, oldest first.
     * Each lists itself when Home syncs, so there are none before that, or without a Home. Those that were taken off
     * the list aren't here.
     */
    external fun listHomeDevices(
        contextHandle: Long,
    ): List<HomeDevice>

    /**
     * Take a device off the list, on all of the person's devices once Home has synced. Returns those that are left.
     * That doesn't lock it out, and it keeps what it has. To keep a lost one from getting more, the person has to block
     * it on the Git server. The device this is asked on is a Conflict.
     */
    external fun removeHomeDevice(
        contextHandle: Long,
        deviceId: String,
    ): List<HomeDevice>

    /** Put a device back on the list, when it was taken off by mistake. Returns the whole list. */
    external fun restoreHomeDevice(
        contextHandle: Long,
        deviceId: String,
    ): List<HomeDevice>

    /**
     * Say what this device calls itself, for the list of devices in Home.
     * Call it whenever the app starts. Core then lists the device at Home's next sync. ssh_key is the fingerprint of
     * the device's own SSH key, if it has one.
     */
    external fun nameThisDevice(
        contextHandle: Long,
        name: String,
        sshKey: String? = null,
    )

    /**
     * Read where a code scanned from another device leads, without the network.
     * Ask the person whether that is their own Home before joining it: what is on this device would move into it. A
     * Conflict if this device already has this Home. Its own may sync somewhere else: use_project_as_home says what
     * happens to it then. What isn't one of these codes is InvalidArgument.
     */
    external fun readHomeCode(
        contextHandle: Long,
        code: String,
    ): HomeToJoin

    /**
     * Ask the device that showed the code to let this one join, and wait for the network.
     * Not ready to use: the fixes for its security review haven't been checked yet. After an error, asking again with the same code is
     * safe. A new code ends the earlier attempt. The attempt is this context's, and goes with it. A Git server that
     * shows another key than the code has is a Conflict. AccessDenied means that the server is the right one, but the
     * person has to let this device in there first.
     */
    external fun askToJoinHome(
        contextHandle: Long,
        code: String,
        deviceName: String,
    )

    /**
     * Look for the other device's answer, and wait for the network. Call it every few seconds.
     * confirmed is whether the person has said that their other device says this one can open Home now. Pass false until the
     * progress has needs_confirming.
     *
     * Once it returns the project, the attempt is over: sync that project, then call use_project_as_home. If the app
     * is stopped in between, ensure_home_project does the last step when the cards are here. A Conflict when this
     * context isn't joining a Home, when somebody else answered the code too, or when what came isn't a Home this
     * device can take: it never replaces a key that is here.
     */
    external fun checkJoiningHome(
        contextHandle: Long,
        confirmed: Boolean,
    ): HomeJoinProgress

    /** Forget the attempt to join a Home, if there is one. The other device's code stays until it's closed. */
    external fun stopJoiningHome(
        contextHandle: Long,
    )
}
