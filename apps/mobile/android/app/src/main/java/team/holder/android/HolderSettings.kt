package team.holder.android

import android.content.Context
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.core.longPreferencesKey
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map
import org.json.JSONObject
import team.holder.android.ui.CardListOrder
import team.holder.android.ui.HolderCardSwipeStyle
import team.holder.android.ui.theme.HolderFontFamilyOption
import team.holder.android.ui.theme.HolderFontSizeOption
import team.holder.android.ui.theme.HolderThemeOption

private val Context.settingsDataStore: DataStore<Preferences> by preferencesDataStore(name = "holder_settings")

/** Purely local UI preferences -- never touches libholder or card content. */
object HolderSettings {
    private val ATTACHMENT_CHOICE_PENDING = booleanPreferencesKey("attachment_choice_pending")
    private val AUTOMATIC_RECOGNITION = booleanPreferencesKey("automatic_recognition")
    private val STRICT_PRIVACY_MODE = booleanPreferencesKey("strict_privacy_mode")
    private val SEPARATE_TITLE_ENABLED = booleanPreferencesKey("separate_title_enabled")
    private val GIT_BACKGROUND_SYNC_ENABLED = booleanPreferencesKey("git_background_sync_enabled")
    private val GIT_BACKGROUND_SYNC_INTERVAL_MINUTES = intPreferencesKey("git_background_sync_interval_minutes")
    private val START_KEYBOARD_PORTRAIT = intPreferencesKey("start_keyboard_height_portrait")
    private val START_KEYBOARD_LANDSCAPE = intPreferencesKey("start_keyboard_height_landscape")
    private val THEME_OPTION = stringPreferencesKey("theme_option")
    private val FONT_SIZE_OPTION = stringPreferencesKey("font_size_option")
    private val FONT_FAMILY_OPTION = stringPreferencesKey("font_family_option")
    private val CARD_SWIPE_STYLE = stringPreferencesKey("card_swipe_style")
    private val CARD_SWIPE_HAPTICS_DISABLED = booleanPreferencesKey("card_swipe_haptics_disabled")
    private val PRESERVE_TRAILING_WHITESPACE = booleanPreferencesKey("preserve_trailing_whitespace")
    private val TRIM_TWO_SPACE_LINE_ENDINGS = booleanPreferencesKey("trim_two_space_line_endings")
    private val MANUAL_CAPITALIZATION = booleanPreferencesKey("manual_capitalization")
    private val TRIM_WHITESPACE_IN_CODE_BLOCKS = booleanPreferencesKey("trim_whitespace_in_code_blocks")
    private val CONFLICT_MARKERS = booleanPreferencesKey("conflict_markers")
    private val SHOW_SYNC_DETAILS = booleanPreferencesKey("show_sync_details")
    private val CARD_LIST_BOARD_VIEW_ENABLED = booleanPreferencesKey("card_list_board_view_enabled")
    private val CARD_LIST_ORDER = stringPreferencesKey("card_list_order")
    private val GIT_SYNC_CONSECUTIVE_FAILURES = intPreferencesKey("git_sync_consecutive_failures")
    private val SNAPSHOT_CONSECUTIVE_FAILURES = intPreferencesKey("snapshot_consecutive_failures")
    private val START_DRAFT = stringPreferencesKey("start_draft")
    private val START_DRAFT_PROJECT_ID = stringPreferencesKey("start_draft_project_id")
    private val START_CARD_PROJECT_ID = stringPreferencesKey("start_card_project_id")
    private val START_CARD_ID = stringPreferencesKey("start_card_id")
    private val EDITOR_SESSION_PROJECT_ID = stringPreferencesKey("editor_session_project_id")
    private val EDITOR_SESSION_CARD_ID = stringPreferencesKey("editor_session_card_id")
    private val EDITOR_SESSION_RECOVERY_KEY = stringPreferencesKey("editor_session_recovery_key")
    private val PRIMARY_LANGUAGE = stringPreferencesKey("primary_language")

    const val DEFAULT_BACKGROUND_SYNC_INTERVAL_MINUTES = 15

    // Storage for the ML Kit choice. Use OnDeviceMlKit, which owns the policy.
    // An old opt-out still applies. Having manual recognition available in older
    // releases did not grant permission to run it automatically.
    internal fun strictPrivacyMode(context: Context): Flow<Boolean?> =
        context.settingsDataStore.data.map { prefs ->
            when {
                prefs[STRICT_PRIVACY_MODE] == true -> true
                prefs[AUTOMATIC_RECOGNITION] == true -> false
                else -> null
            }
        }

    internal fun attachmentChoicePending(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[ATTACHMENT_CHOICE_PENDING] == true }

    internal suspend fun requestAttachmentChoice(context: Context) {
        context.settingsDataStore.edit {
            if (it[STRICT_PRIVACY_MODE] != true && it[AUTOMATIC_RECOGNITION] != true) {
                it[ATTACHMENT_CHOICE_PENDING] = true
            }
        }
    }

    internal suspend fun setStrictPrivacyMode(context: Context, enabled: Boolean?) {
        context.settingsDataStore.edit {
            it[STRICT_PRIVACY_MODE] = enabled == true
            it[AUTOMATIC_RECOGNITION] = enabled == false
            it.remove(ATTACHMENT_CHOICE_PENDING)
        }
    }

    // Storage for the Primary language. Use PrimaryLanguage, which checks the value.
    internal fun primaryLanguageTag(context: Context): Flow<String?> =
        context.settingsDataStore.data.map { it[PRIMARY_LANGUAGE] }

    internal suspend fun setPrimaryLanguageTag(context: Context, language: String) {
        context.settingsDataStore.edit { it[PRIMARY_LANGUAGE] = language }
    }

    internal suspend fun seedPrimaryLanguageTag(context: Context, language: String) {
        context.settingsDataStore.edit {
            if (it[PRIMARY_LANGUAGE] == null) it[PRIMARY_LANGUAGE] = language
        }
    }

    /** When true, cards are edited with a distinct Title field (today's behavior). When
     * false, there's no Title field -- the first non-blank line of the body is the title. */
    fun separateTitleEnabled(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[SEPARATE_TITLE_ENABLED] ?: true }

    suspend fun setSeparateTitleEnabled(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[SEPARATE_TITLE_ENABLED] = enabled }
    }

    /** On by default: pulling in the background is how changes from another device arrive
     * without a manual "Sync now". It costs little when nothing has a remote (the worker finds
     * no project to sync) and can be switched off in Settings > Sync. */
    fun gitBackgroundSyncEnabled(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[GIT_BACKGROUND_SYNC_ENABLED] ?: GIT_BACKGROUND_SYNC_DEFAULT }

    const val GIT_BACKGROUND_SYNC_DEFAULT = true

    /** Forgets the user's choice, so [gitBackgroundSyncEnabled] reports the default again. */
    internal suspend fun clearGitBackgroundSyncEnabled(context: Context) {
        context.settingsDataStore.edit { it.remove(GIT_BACKGROUND_SYNC_ENABLED) }
    }

    suspend fun setGitBackgroundSyncEnabled(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[GIT_BACKGROUND_SYNC_ENABLED] = enabled }
    }

    /** WorkManager's periodic-work floor is 15 minutes; this is never allowed below that. */
    fun gitBackgroundSyncIntervalMinutes(context: Context): Flow<Int> =
        context.settingsDataStore.data.map {
            it[GIT_BACKGROUND_SYNC_INTERVAL_MINUTES] ?: DEFAULT_BACKGROUND_SYNC_INTERVAL_MINUTES
        }

    suspend fun setGitBackgroundSyncIntervalMinutes(context: Context, minutes: Int) {
        context.settingsDataStore.edit {
            it[GIT_BACKGROUND_SYNC_INTERVAL_MINUTES] = minutes.coerceAtLeast(DEFAULT_BACKGROUND_SYNC_INTERVAL_MINUTES)
        }
    }

    fun themeOption(context: Context): Flow<HolderThemeOption> =
        context.settingsDataStore.data.map { prefs ->
            prefs[THEME_OPTION]?.let { stored ->
                runCatching { HolderThemeOption.valueOf(stored) }.getOrNull()
            } ?: HolderThemeOption.SYSTEM
        }

    suspend fun setThemeOption(context: Context, option: HolderThemeOption) {
        context.settingsDataStore.edit { it[THEME_OPTION] = option.name }
    }

    fun fontSizeOption(context: Context): Flow<HolderFontSizeOption> =
        context.settingsDataStore.data.map { prefs ->
            prefs[FONT_SIZE_OPTION]?.let { stored ->
                runCatching { HolderFontSizeOption.valueOf(stored) }.getOrNull()
            } ?: HolderFontSizeOption.SYSTEM
        }

    suspend fun setFontSizeOption(context: Context, option: HolderFontSizeOption) {
        context.settingsDataStore.edit { it[FONT_SIZE_OPTION] = option.name }
    }

    fun fontFamilyOption(context: Context): Flow<HolderFontFamilyOption> =
        context.settingsDataStore.data.map { prefs ->
            prefs[FONT_FAMILY_OPTION]?.let { stored ->
                runCatching { HolderFontFamilyOption.valueOf(stored) }.getOrNull()
            } ?: HolderFontFamilyOption.DEFAULT
        }

    suspend fun setFontFamilyOption(context: Context, option: HolderFontFamilyOption) {
        context.settingsDataStore.edit { it[FONT_FAMILY_OPTION] = option.name }
    }

    fun cardSwipeStyle(context: Context): Flow<HolderCardSwipeStyle> =
        context.settingsDataStore.data.map { prefs ->
            prefs[CARD_SWIPE_STYLE]?.let { stored ->
                runCatching { HolderCardSwipeStyle.valueOf(stored) }.getOrNull()
            } ?: HolderCardSwipeStyle.SLIDE
        }

    suspend fun setCardSwipeStyle(context: Context, option: HolderCardSwipeStyle) {
        context.settingsDataStore.edit { it[CARD_SWIPE_STYLE] = option.name }
    }

    /** Off by default: swiping between sibling cards gives a light tick on landing and a firmer
     * bump against the first/last card (see CardViewPagerScreen). On silences both. */
    fun cardSwipeHapticsDisabled(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[CARD_SWIPE_HAPTICS_DISABLED] ?: false }

    suspend fun setCardSwipeHapticsDisabled(context: Context, disabled: Boolean) {
        context.settingsDataStore.edit { it[CARD_SWIPE_HAPTICS_DISABLED] = disabled }
    }

    /** Off by default: a card's raw Markdown gets its trailing whitespace cleaned up on save
     * (see [team.holder.android.ui.markdown.trimTrailingWhitespaceForSave]). On disables that
     * entirely -- whatever was typed or pasted is saved byte-for-byte, and
     * [trimTwoSpaceLineEndings]/[trimWhitespaceInCodeBlocks] are moot. */
    fun preserveTrailingWhitespace(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[PRESERVE_TRAILING_WHITESPACE] ?: false }

    suspend fun setPreserveTrailingWhitespace(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[PRESERVE_TRAILING_WHITESPACE] = enabled }
    }

    /** Off by default: a genuine hard-break run (2+ literal trailing spaces) is preserved,
     * canonicalized to exactly 2. On strips it to 0 like any other trailing whitespace, so the
     * two-space hard-break convention can never survive a save. No effect when
     * [preserveTrailingWhitespace] is on. */
    fun trimTwoSpaceLineEndings(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[TRIM_TWO_SPACE_LINE_ENDINGS] ?: false }

    suspend fun setTrimTwoSpaceLineEndings(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[TRIM_TWO_SPACE_LINE_ENDINGS] = enabled }
    }

    /** Off by default: the card editor asks the keyboard to start each sentence (after a full
     * stop or a line break) with a capital letter, as notes apps do. On leaves capitals to the
     * user, for code, commands or other lower-case text. */
    fun manualCapitalization(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[MANUAL_CAPITALIZATION] ?: false }

    suspend fun setManualCapitalization(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[MANUAL_CAPITALIZATION] = enabled }
    }

    /** Off by default: Combine, on a card that changed on two devices, puts one version's
     * lines after the other's at each clash. On wraps each clash in git's conflict markers
     * (<<<<<<<, =======, >>>>>>>), as the Desktop's "Git conflict markers" preference does. */
    fun conflictMarkers(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[CONFLICT_MARKERS] ?: false }

    suspend fun setConflictMarkers(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[CONFLICT_MARKERS] = enabled }
    }

    /** Off by default: project pages show what a person needs and keep the rest out of the way.
     * On shows Push and Pull, raw sync statuses, pasting a device's request by hand, and every
     * page's output pane, for developers and the curious. */
    fun showSyncDetails(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[SHOW_SYNC_DETAILS] ?: false }

    suspend fun setShowSyncDetails(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[SHOW_SYNC_DETAILS] = enabled }
    }

    /** Off by default: lines inside a fenced code block are exempt from all trailing-whitespace
     * cleanup, since that whitespace may be literal pasted content. On strips it there too. No
     * effect when [preserveTrailingWhitespace] is on. */
    fun trimWhitespaceInCodeBlocks(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[TRIM_WHITESPACE_IN_CODE_BLOCKS] ?: false }

    suspend fun setTrimWhitespaceInCodeBlocks(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[TRIM_WHITESPACE_IN_CODE_BLOCKS] = enabled }
    }

    /** Off by default: CardListScreen shows every one of a project's cards as one flat list
     * (today's behavior). On scopes it to one hierarchy level at a time -- folder-style rows
     * for cards with children, drilling in on tap, with a breadcrumb trail back up. */
    fun boardViewEnabled(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[CARD_LIST_BOARD_VIEW_ENABLED] ?: false }

    suspend fun setBoardViewEnabled(context: Context, enabled: Boolean) {
        context.settingsDataStore.edit { it[CARD_LIST_BOARD_VIEW_ENABLED] = enabled }
    }

    /** The plain card list's order (Board view off), the same for every project. Last
     * modified by default. */
    fun cardListOrder(context: Context): Flow<CardListOrder> =
        context.settingsDataStore.data.map { prefs ->
            prefs[CARD_LIST_ORDER]?.let { stored ->
                runCatching { CardListOrder.valueOf(stored) }.getOrNull()
            } ?: CardListOrder.LAST_MODIFIED
        }

    suspend fun setCardListOrder(context: Context, order: CardListOrder) {
        context.settingsDataStore.edit { it[CARD_LIST_ORDER] = order.name }
    }

    /** Non-secret local config for a connected storage provider (e.g. Drive's connected
     * account email and shared folder id) -- null when [providerId] isn't connected. One
     * generic slot per provider id rather than a dedicated field per provider, so a second
     * storage backend (S3, WebDAV, ...) doesn't need its own copy-pasted pair of settings
     * keys; see RESOURCE_STORAGE_ROADMAP.md's step 1. Deliberately never used for secrets --
     * an S3 secret key belongs in the Android keyring (see AndroidKeyringStore), same as
     * GoogleDriveAuth never stores an OAuth token here either. */
    fun connectedProviderConfig(context: Context, providerId: String): Flow<Map<String, String>?> =
        context.settingsDataStore.data.map { prefs ->
            prefs[connectedProviderConfigKey(providerId)]?.let(::decodeProviderConfig)
        }

    suspend fun setConnectedProviderConfig(context: Context, providerId: String, config: Map<String, String>?) {
        context.settingsDataStore.edit { prefs ->
            val key = connectedProviderConfigKey(providerId)
            if (config == null) prefs.remove(key) else prefs[key] = encodeProviderConfig(config)
        }
    }

    private fun connectedProviderConfigKey(providerId: String) =
        stringPreferencesKey("connected_provider_config:$providerId")

    private fun encodeProviderConfig(config: Map<String, String>): String = JSONObject(config).toString()

    private fun decodeProviderConfig(json: String): Map<String, String> {
        val obj = JSONObject(json)
        return obj.keys().asSequence().associateWith { obj.getString(it) }
    }

    /** Whether the one-time "keep your existing projects safe and synced with GitHub?"
     * offer (see GITHUB_INTEGRATION_ANDROID_PLAN.md's "Future work: back-filling
     * pre-existing local-only projects") has already been shown -- true the moment it's
     * checked, whether or not anything was eligible or she accepted anything. Never reset,
     * including across disconnect/reconnect -- a genuine one-time-ever flag, not
     * connection-state-derived, so it can't re-fire on every reconnect. */
    fun githubBackfillOfferShown(context: Context): Flow<Boolean> =
        context.settingsDataStore.data.map { it[GITHUB_BACKFILL_OFFER_SHOWN] ?: false }

    suspend fun setGithubBackfillOfferShown(context: Context, shown: Boolean) {
        context.settingsDataStore.edit { it[GITHUB_BACKFILL_OFFER_SHOWN] = shown }
    }


    /** The largest card `updated_at` that was reflected in the most recently *successfully*
     * regenerated backup snapshot -- compared against the device's current max (see
     * `SnapshotWriter.deviceMaxUpdatedAt`) to decide whether a scheduled regeneration
     * (`SnapshotWorker`) has anything new to write. 0, the default, means "no snapshot has
     * ever been written," which compares as dirty against any real card. */
    fun lastSnapshotMaxUpdatedAt(context: Context): Flow<Long> =
        context.settingsDataStore.data.map { it[LAST_SNAPSHOT_MAX_UPDATED_AT] ?: 0L }

    suspend fun setLastSnapshotMaxUpdatedAt(context: Context, updatedAt: Long) {
        context.settingsDataStore.edit { it[LAST_SNAPSHOT_MAX_UPDATED_AT] = updatedAt }
    }

    /** Consecutive GitSyncWorker runs where at least one project's attempted push/pull failed
     * (see sync_reliability.md and GitSyncWorker's own doc comment) -- reset to 0 the moment a
     * run's every attempted push/pull succeeds. A run with nothing to attempt at all (no project
     * has a configured git remote) leaves this untouched: neither success nor failure, since
     * nothing was actually tried. Crossing [team.holder.android.diagnostics.RELIABILITY_FAILURE_THRESHOLD]
     * posts one notification via [team.holder.android.diagnostics.ReliabilityNotifier], not
     * repeated on every subsequent failing tick until a success resets it. */
    fun gitSyncConsecutiveFailures(context: Context): Flow<Int> =
        context.settingsDataStore.data.map { it[GIT_SYNC_CONSECUTIVE_FAILURES] ?: 0 }

    suspend fun setGitSyncConsecutiveFailures(context: Context, count: Int) {
        context.settingsDataStore.edit { it[GIT_SYNC_CONSECUTIVE_FAILURES] = count }
    }

    /** Same shape and role as [gitSyncConsecutiveFailures], for SnapshotWorker: consecutive runs
     * where an actually-attempted regeneration (shouldRegenerate true) failed, reset on the next
     * one that succeeds. A tick where shouldRegenerate was false (nothing changed since the last
     * snapshot) leaves this untouched. */
    fun snapshotConsecutiveFailures(context: Context): Flow<Int> =
        context.settingsDataStore.data.map { it[SNAPSHOT_CONSECUTIVE_FAILURES] ?: 0 }

    suspend fun setSnapshotConsecutiveFailures(context: Context, count: Int) {
        context.settingsDataStore.edit { it[SNAPSHOT_CONSECUTIVE_FAILURES] = count }
    }

    private val GITHUB_BACKFILL_OFFER_SHOWN = booleanPreferencesKey("github_backfill_offer_shown")
    private val LAST_SNAPSHOT_MAX_UPDATED_AT = longPreferencesKey("last_snapshot_max_updated_at")

    /** How many times a help box ("What is a Project?", "What is a Card?") has been shown open by
     * itself, by topic. See [team.holder.android.ui.rememberHelpState]. */
    fun helpViews(context: Context, topic: String): Flow<Int> =
        context.settingsDataStore.data.map { it[intPreferencesKey("${topic}_help_views")] ?: 0 }

    suspend fun setHelpViews(context: Context, topic: String, views: Int) {
        context.settingsDataStore.edit { it[intPreferencesKey("${topic}_help_views")] = views }
    }

    /** The start screen's unsaved quick-entry text, kept across app restarts. Device-local and
     * transient on purpose: it becomes a real card (in the project files) only when saved. */
    /** The card being written in the start page's box (project, card), until its Done. */
    fun startCard(context: Context): Flow<Pair<String, String>?> =
        context.settingsDataStore.data.map { prefs ->
            val projectId = prefs[START_CARD_PROJECT_ID]
            val cardId = prefs[START_CARD_ID]
            if (projectId != null && cardId != null) projectId to cardId else null
        }

    suspend fun setStartCard(context: Context, projectId: String?, cardId: String?) {
        context.settingsDataStore.edit {
            if (projectId == null || cardId == null) {
                it.remove(START_CARD_PROJECT_ID)
                it.remove(START_CARD_ID)
            } else {
                it[START_CARD_PROJECT_ID] = projectId
                it[START_CARD_ID] = cardId
            }
        }
    }

    /** Text left in the start page's box by a version that kept it as a draft rather than a
     * card; read once, to turn it into a card. */
    fun startDraft(context: Context): Flow<String> =
        context.settingsDataStore.data.map { it[START_DRAFT] ?: "" }

    suspend fun setStartDraft(context: Context, draft: String) {
        context.settingsDataStore.edit {
            if (draft.isEmpty()) it.remove(START_DRAFT) else it[START_DRAFT] = draft
        }
    }

    /** The project last picked for the start screen's quick entry; null means Home. */
    /** The keyboard's full height in pixels, last seen on the start page in this orientation,
     * so the writing box can rest at the size it will have with the keyboard up. 0 if never seen. */
    fun startKeyboardHeight(context: Context, landscape: Boolean): Flow<Int> =
        context.settingsDataStore.data.map { it[if (landscape) START_KEYBOARD_LANDSCAPE else START_KEYBOARD_PORTRAIT] ?: 0 }

    suspend fun setStartKeyboardHeight(context: Context, landscape: Boolean, height: Int) {
        context.settingsDataStore.edit { it[if (landscape) START_KEYBOARD_LANDSCAPE else START_KEYBOARD_PORTRAIT] = height }
    }

    fun startDraftProjectId(context: Context): Flow<String?> =
        context.settingsDataStore.data.map { it[START_DRAFT_PROJECT_ID] }

    suspend fun setStartDraftProjectId(context: Context, projectId: String?) {
        context.settingsDataStore.edit {
            if (projectId == null) it.remove(START_DRAFT_PROJECT_ID) else it[START_DRAFT_PROJECT_ID] = projectId
        }
    }

    /** The card editor that was open when Holder last went away, so a cold start can reopen it
     * (issue #447). [cardId] is null for a new card not created yet; [recoveryKey] then finds
     * the card its recovery copy was saved into. */
    data class EditorSession(val projectId: String, val cardId: String?, val recoveryKey: String)

    fun editorSession(context: Context): Flow<EditorSession?> =
        context.settingsDataStore.data.map { prefs ->
            val projectId = prefs[EDITOR_SESSION_PROJECT_ID] ?: return@map null
            val key = prefs[EDITOR_SESSION_RECOVERY_KEY] ?: return@map null
            EditorSession(projectId, prefs[EDITOR_SESSION_CARD_ID], key)
        }

    suspend fun setEditorSession(context: Context, session: EditorSession?) {
        context.settingsDataStore.edit {
            if (session == null) {
                it.remove(EDITOR_SESSION_PROJECT_ID)
                it.remove(EDITOR_SESSION_CARD_ID)
                it.remove(EDITOR_SESSION_RECOVERY_KEY)
            } else {
                it[EDITOR_SESSION_PROJECT_ID] = session.projectId
                if (session.cardId == null) it.remove(EDITOR_SESSION_CARD_ID) else it[EDITOR_SESSION_CARD_ID] = session.cardId
                it[EDITOR_SESSION_RECOVERY_KEY] = session.recoveryKey
            }
        }
    }
}
