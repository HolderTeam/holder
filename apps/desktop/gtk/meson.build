project('holder-gtk', ['vala', 'c'], version: run_command('python3', 'scripts/product_version.py', check: true).stdout().strip())

if host_machine.system() == 'windows'
  add_project_arguments('--define=HOLDER_WINDOWS', language: 'vala')
endif

fs = import('fs')
version_source = fs.is_file('../../../VERSION') ? '../../../VERSION' : 'VERSION'
# Register the version input so a version-only change reconfigures Meson too.
configure_file(input: version_source, output: 'product-version.txt', copy: true)

gnome = import('gnome')
datadir = get_option('datadir')

# Suppress C compiler noise from Vala-generated code while retaining valac's diagnostics.
# Keep this target-specific so hand-written C retains its normal warning checks.
cc = meson.get_compiler('c')
vala_generated_c_args = cc.get_supported_arguments(['-w'])
# For the app and its tests. The header says why.
if host_machine.system() == 'windows'
  vala_generated_c_args += ['-include', meson.current_source_dir() / 'src/services/windows/exit_during_class_scan.h']
endif

# Hand-written C is built as its own library so vala_generated_c_args never applies to it.
hidden_process_lib = static_library(
  'holder-hidden-process',
  'src/services/windows/hidden_process.c',
  dependencies: [dependency('gio-2.0')],
  install: false,
)
hidden_process_link = []
open_holder_link = []
if host_machine.system() == 'windows'
  open_holder_link = static_library(
    'holder-open-holder',
    'src/services/windows/open_holder.c',
    dependencies: [dependency('glib-2.0')],
    install: false,
  )
endif

command_capture_lib = static_library(
  'holder-command-capture',
  'src/services/windows/command_capture.c',
  dependencies: [dependency('gio-2.0')],
  install: false,
)

# The QR code for adding a phone.
qr_code_lib = static_library(
  'holder-qr-code',
  ['src/services/qr_code.c', 'third_party/qrcodegen/qrcodegen.c'],
  include_directories: include_directories('third_party/qrcodegen'),
  dependencies: [dependency('glib-2.0')],
  install: false,
)

# Says where a GTK test's startup is stuck. Only Windows reports anything.
startup_watch_lib = static_library(
  'holder-test-startup-watch',
  'tests/support/startup_watch.c',
  dependencies: [
    dependency('glib-2.0'),
    cc.find_library('dbghelp', required: host_machine.system() == 'windows'),
  ],
  build_by_default: false,
)

if get_option('tests')
  command_capture_portability_test = executable(
    'holder-command-capture-portability-tests',
    'tests/command_capture_portability_test.c',
    dependencies: [dependency('gio-2.0')],
    link_with: [command_capture_lib],
    install: false,
  )
  test('holder-command-capture-portability-tests', command_capture_portability_test)
endif

if host_machine.system() == 'windows' and get_option('tests')
  command_capture_test = executable(
    'holder-windows-command-capture-tests',
    'tests/windows_command_capture_test.c',
    dependencies: [dependency('gio-2.0')],
    link_with: [command_capture_lib],
    win_subsystem: 'windows',
    install: false,
  )
  test('holder-windows-command-capture-tests', command_capture_test)

  startup_watch_test = executable(
    'holder-windows-startup-watch-tests',
    'tests/windows_startup_watch_test.c',
    dependencies: [dependency('glib-2.0')],
    link_with: [startup_watch_lib],
    install: false,
  )
  test('holder-windows-startup-watch-tests', startup_watch_test)
endif

config_data = configuration_data()
config_data.set('HOLDER_VERSION', meson.project_version())
config_data.set('HOLDER_PLATFORM', host_machine.system())

# The daemon API range this app supports, from the same file the release publishes.
daemon_api_range = run_command(
  find_program('python3'),
  '-c',
  'import json,sys; r=json.load(open(sys.argv[1]))["daemon_api"]; print(r["minimum"], r["maximum_exclusive"])',
  files('compatibility/daemon-api.json'),
  check: true,
).stdout().strip().split(' ')
config_data.set('DAEMON_API_MIN', daemon_api_range[0])
config_data.set('DAEMON_API_MAX_EXCLUSIVE', daemon_api_range[1])

holder_config = configure_file(
  input: 'src/config.vala.in',
  output: 'config.vala',
  configuration: config_data,
)

subdir('data')

test_env = environment()
test_home_dir = meson.current_build_dir() / 'test-home'
test_env.set('GSETTINGS_BACKEND', 'memory')
test_env.set('GSETTINGS_SCHEMA_DIR', meson.current_build_dir() / 'data')
test_env.set('HOLDER_DESKTOP_TEST_PLATFORM', host_machine.system())
if host_machine.system() == 'linux'
  test_env.set('GTK_A11Y', 'atspi')
  test_env.set('NO_AT_BRIDGE', '0')
endif
test_env.set('XDG_CACHE_HOME', test_home_dir / 'cache')
test_env.set('XDG_CONFIG_HOME', test_home_dir / 'config')
test_env.set('XDG_DATA_HOME', test_home_dir / 'data')
test_env.set('XDG_STATE_HOME', test_home_dir / 'state')
add_test_setup(
  'default',
  env: test_env,
  exe_wrapper: [find_program('python3'), meson.current_source_dir() / 'tests/run_with_test_tmp.py'],
  is_default: true,
)

install_data(
  'data/team.holder.Holder.desktop',
  install_dir: join_paths(datadir, 'applications'),
)

install_data(
  'data/team.holder.Holder.metainfo.xml',
  install_dir: join_paths(datadir, 'metainfo'),
)

install_data(
  'img/holder.jpg',
  install_dir: join_paths(datadir, 'holder-desktop'),
  rename: 'holder.jpg',
)

install_data(
  'third_party/qrcodegen/LICENSE',
  install_dir: join_paths(datadir, 'holder-desktop'),
  rename: 'qrcodegen-licence.txt',
)

foreach icon_size : ['16x16', '24x24', '32x32', '48x48', '64x64', '128x128', '256x256', '512x512']
  install_data(
    'data/icons/hicolor' / icon_size / 'apps/team.holder.Holder.png',
    install_dir: join_paths(datadir, 'icons', 'hicolor', icon_size, 'apps'),
  )
endforeach

install_man('man/holder-desktop.1')

gtk_dep = dependency('gtk4', version: '>=4.14')
calendar_compat_vala_args = []
# Vala's GTK bindings can lag behind the installed GTK library.
calendar_has_set_date = meson.get_compiler('vala').compiles('''
  void main() {
    var calendar = new Gtk.Calendar();
    calendar.set_date(new GLib.DateTime.now_local());
  }
''', args: ['--pkg=gtk4'], name: 'Gtk.Calendar.set_date Vala binding')
if gtk_dep.version().version_compare('>=4.20') and calendar_has_set_date
  calendar_compat_vala_args += ['--define=GTK_CALENDAR_HAS_SET_DATE']
endif

deps = [
  gtk_dep,
  dependency('poppler-glib'),
  dependency('libadwaita-1', version: '>=1.5'),
  dependency('gtksourceview-5'),
  dependency('libspelling-1'),
  dependency('gio-2.0'),
  dependency('gee-0.8'),
  dependency('libsoup-3.0'),
  dependency('json-glib-1.0'),
]

terminal_backend = 'disabled'
if get_option('terminal')
  if host_machine.system() == 'windows'
    terminal_backend = 'windows-external'
  else
    terminal_backend = 'vte'
  endif
endif

terminal_compat_vala_args = []
if terminal_backend == 'vte'
  vte_dep = dependency('vte-2.91-gtk4')
  deps += vte_dep
  if vte_dep.version().version_compare('>=0.78')
    terminal_compat_vala_args += ['--define=VTE_0_78']
  endif
endif

# Everything but the entry point, so the app view tests can build the same program around their
# own main.
sources = [
  holder_config,
  'src/app.vala',
  'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/terminal_session.vala',
  'src/models/toolbox_nav.vala',
  'src/models/project_place.vala',
  'src/state/app_state.vala',
  'src/state/editor_draft_state.vala',
  'src/state/activity_log.vala',
  'src/services/core_interfaces.vala',
  'src/services/app_settings.vala',
  'src/services/calendar_compat.vala',
  'src/services/editor_font_style.vala',
  'src/services/app_font.vala',
  'src/views/components/font_choice.vala',
  'src/services/editor_recovery_draft_service.vala',
  'src/services/powershell_transcript.vala',
  'src/services/print_service.vala',
  'src/services/git_sync_service.vala',
  'src/services/resources_service.vala',
  'src/services/asset_cache.vala',
  'src/services/update_check.vala',
  'src/utils/main_key.vala',
  'src/utils/text_utils.vala',
  'src/views/project_row.vala',
  'src/views/sidebar.vala',
  'src/views/components/code_block_colours.vala',
  'src/views/components/markdown_highlighting.vala',
  'src/views/ai_panel/conversation_view.vala',
  'src/models/ai_card_proposal.vala',
  'src/models/ai_connection_proposal.vala',
  'src/models/ai_change_plan.vala',
  'src/views/ai_panel.vala',
  'src/views/ai_panel/assignments.vala',
  'src/views/ai_panel/delegation.vala',
  'src/views/ai_panel/card_review.vala',
  'src/views/asset_preview_pane.vala',
  'src/views/editor_whitespace_cleaner.vala',
  'src/views/editor_text_merger.vala',
  'src/views/inline_resource_image_renderer.vala',
  'src/views/settings_dialog.vala',
  'src/views/preferences_dialog.vala',
  'src/views/search.vala',
  'src/views/flowboard_pane.vala',
  'src/views/components/navigation_breadcrumbs.vala',
  'src/views/components/web_link_dialog.vala',
  'src/views/components/tool_action_bar.vala',
  'src/views/adapters/windows_monospace.vala',
  'src/views/adapters/windows_text_size.vala',
  'src/views/adapters/window_close_host.vala',
  'src/views/adapters/window_inline_image_sink.vala',
  'src/views/adapters/window_local_info.vala',
  'src/views/adapters/window_recovery_context.vala',
  'src/views/adapters/window_find_replace_ops.vala',
  'src/views/adapters/window_event_endpoints.vala',
  'src/views/adapters/window_internal_link_navigator.vala',
  'src/views/adapters/window_editor_renderer.vala',
  'src/views/adapters/window_activity_feedback.vala',
  'src/views/adapters/window_actions.vala',
  'src/views/adapters/update_dialog.vala',
  'src/views/adapters/card_action_dialog.vala',
  'src/views/adapters/repository_lock_dialog.vala',
  'src/views/adapters/missing_projects_dialog.vala',
  'src/views/add_device_dialog.vala',
  'src/views/devices_group.vala',
  'src/views/components/qr_code.vala',
  'src/views/adapters/project_create_dialog.vala',
  'src/views/adapters/recovery_dialog.vala',
  'src/views/adapters/conflict_comparison_dialog.vala',
  'src/views/components/signal_scope.vala',
  'src/views/adapters/window_sidebar_events.vala',
  'src/views/adapters/window_selection_editor_events.vala',
  'src/views/adapters/window_lifecycle_events.vala',
  'src/views/adapters/window_workspace_events.vala',
  'src/views/adapters/window_state_events.vala',
  'src/views/card_details_pane.vala',
  'src/views/panel_dividers.vala',
  'src/views/project_places_pane.vala',
  'src/views/toolbox.vala',
  'src/controllers/card_suggestions.vala',
  'src/views/toolbox/tags_tool_view.vala',
  'src/views/terminal_panel.vala',
  'src/views/toolbox/tool_adapter.vala',
  'src/views/toolbox/connections_tool_view.vala',
  'src/controllers/ai_config_presenter.vala',
  'src/controllers/ai_config_drafts.vala',
  'src/views/assistant_settings.vala',
  'src/views/ai_panel/narrow_layout.vala',
  'src/views/ai_panel/provider_plan.vala',
  'src/views/languages_settings.vala',
  'src/views/scripts_settings.vala',
  'src/controllers/debug_log.vala',
  'src/views/about_dialog.vala',
  'src/views/toolbox/flowboard_tool_view.vala',
  'src/services/server_identity.vala',
  'src/controllers/keep_safe_text.vala',
  'src/controllers/sync_overview.vala',
  'src/controllers/new_project_sync.vala',
  'src/views/sync_groups.vala',
  'src/views/components/card_bar.vala',
  'src/views/components/panel_menu.vala',
  'src/views/components/locked_page.vala',
  'src/views/components/safety_line.vala',
  'src/views/components/running_line.vala',
  'src/controllers/script_runs.vala',
  'src/views/components/server_question.vala',
  'src/controllers/server_access.vala',
  'src/views/adapters/file_picker.vala',
  'src/views/adapters/font_picker.vala',
  'src/views/adapters/text_clipboard.vala',
  'src/views/toolbox/resources_tool_view.vala',
  'src/views/toolbox/milestones_tool_view.vala',
  'src/views/toolbox/scripts_tool_view.vala',
  'src/utils/code_changes.vala',
  'src/views/toolbox/history_tool_view.vala',
  'src/controllers/github_sharing_text.vala',
  'src/controllers/shared_project_sync.vala',
  'src/controllers/guided_setup.vala',
  'src/views/components/github_account_box.vala',
  'src/views/components/server_key_row.vala',
  'src/views/let_in_dialog.vala',
  'src/views/keep_safe_dialog.vala',
  'src/views/components/join_project_view.vala',
  'src/views/github_access_section.vala',
  'src/views/card_titles_section.vala',
  'src/controllers/project_invite.vala',
  'src/views/invite_dialog.vala',
  'src/views/recovery_file_dialog.vala',
  'src/views/components/password_field.vala',
  'src/views/components/dialog_parts.vala',
  'src/views/sharing_settings.vala',
  'src/services/project_overrides.vala',
  'src/views/project_override_row.vala',
  'src/views/overrides_settings.vala',
  'src/controllers/sync_text.vala',
  'src/views/change_server_dialog.vala',
  'src/views/sync_settings.vala',
  'src/views/storage_settings.vala',
  'src/views/project_settings_dialog.vala',
  'src/views/toolbox/trash_tool_view.vala',
  'src/services/ui_adapters.vala',
  'src/views/workspace_pane.vala',
  'src/controllers/main.vala',
  'src/controllers/backend_session.vala',
  'src/controllers/main_bootstrap.vala',
  'src/controllers/store_sync.vala',
  'src/controllers/main_overview.vala',
  'src/controllers/main_project_flow.vala',
  'src/controllers/main_card_load.vala',
  'src/controllers/projects.vala',
  'src/controllers/cards.vala',
  'src/controllers/editor_save.vala',
  'src/controllers/search.vala',
  'src/controllers/project_create.vala',
  'src/controllers/share.vala',
  'src/controllers/card_append.vala',
  'src/controllers/search_selection.vala',
  'src/controllers/activity_log.vala',
  'src/controllers/activity_reducer.vala',
  'src/controllers/window_feedback_format.vala',
  'src/controllers/selection_request.vala',
  'src/controllers/selection_intent.vala',
  'src/controllers/selection_intent_orchestrator.vala',
  'src/controllers/explorer_selection.vala',
  'src/controllers/sidebar_data_renderer.vala',
  'src/controllers/sidebar_selection_renderer.vala',
  'src/controllers/selection.vala',
  'src/controllers/selection_transition.vala',
  'src/controllers/window_geometry.vala',
  'src/controllers/workspace_layout.vala',
  'src/controllers/panel_width_tracker.vala',
  'src/controllers/flowboard_presenter.vala',
  'src/controllers/place_visit.vala',
  'src/controllers/project_lock.vala',
  'src/controllers/shell_keys.vala',
  'src/controllers/toolbox_breadcrumb.vala',
  'src/controllers/toolbox_event_orchestrator.vala',
  'src/controllers/window_feedback_orchestrator.vala',
  'src/controllers/window_action_binder.vala',
  'src/controllers/window_flowboard_event_binder.vala',
  'src/controllers/ai_threads.vala',
  'src/controllers/ai_run.vala',
  'src/controllers/ai_nudge.vala',
  'src/controllers/ai_panel_event_orchestrator.vala',
  'src/services/uri_launcher.vala',
  'src/views/adapters/print_ui.vala',
  'src/controllers/git_sync_presenter.vala',
  'src/controllers/git_sync.vala',
  'src/controllers/git_sync_outcomes.vala',
  'src/controllers/resources.vala',
  'src/controllers/tool_scope_presenter.vala',
  'src/controllers/storage_location_draft.vala',
  'src/controllers/storage_locations.vala',
  'src/controllers/storage_location_presenter.vala',
  'src/controllers/google_drive_connect.vala',
  'src/controllers/resource_draft.vala',
  'src/controllers/resources_presenter.vala',
  'src/controllers/asset_preview.vala',
  'src/controllers/asset_preview_presenter.vala',
  'src/controllers/tags_presenter.vala',
  'src/controllers/inline_image_decoration_plan.vala',
  'src/controllers/connections.vala',
  'src/controllers/connections_refresh_planner.vala',
  'src/controllers/connections_empty_state.vala',
  'src/controllers/connections_add_link.vala',
  'src/controllers/connections_relations_presenter.vala',
  'src/controllers/connections_board_presenter.vala',
  'src/controllers/connections_board_geometry.vala',
  'src/controllers/connections_board_builder.vala',
  'src/controllers/history_lane_layout.vala',
  'src/controllers/history_presenter.vala',
  'src/controllers/project_history_presenter.vala',
  'src/controllers/history.vala',
  'src/controllers/milestones_presenter.vala',
  'src/controllers/milestone_draft.vala',
  'src/controllers/milestones.vala',
  'src/controllers/window_close_guard.vala',
  'src/controllers/asset_import_flow.vala',
  'src/controllers/attachment_selection.vala',
  'src/controllers/inline_image_refresh.vala',
  'src/controllers/effective_selection.vala',
  'src/controllers/window_presenter.vala',
  'src/controllers/terminal.vala',
  'src/controllers/flowboard.vala',
  'src/controllers/flowboard_context.vala',
  'src/controllers/trash.vala',
  'src/controllers/tool_help.vala',
  'src/controllers/find_replace_ops.vala',
  'src/controllers/find_replace.vala',
  'src/controllers/app_transition.vala',
  'src/controllers/main_signal_binder.vala',
  'src/controllers/local_info.vala',
  'src/controllers/local_info_flow.vala',
  'src/controllers/recovery.vala',
  'src/controllers/recovery_dialog_ops.vala',
  'src/controllers/recovery_ui.vala',
  'src/controllers/internal_link.vala',
  'src/controllers/tag_navigation.vala',
  'src/controllers/editor_navigation_resolver.vala',
  'src/controllers/dialog_text_presenter.vala',
  'src/controllers/tag_highlighting.vala',
  'src/controllers/markdown_editing.vala',
  'src/controllers/markdown_key_map.vala',
  'src/controllers/markdown_selection.vala',
  'src/controllers/markdown_links.vala',
  'src/controllers/web_link.vala',
  'src/controllers/markdown_resource_images.vala',
  'src/controllers/editor_spellcheck.vala',
  'src/services/discovery.vala',
  'src/services/presence_stream.vala',
  'src/services/backend_ensure.vala',
  'src/services/bundle_environment.vala',
  'src/services/recovery_service.vala',
  'src/services/http_transport.vala',
  'src/services/parsers/common.vala',
  'src/services/parsers/health.vala',
  'src/services/parsers/projects.vala',
  'src/services/parsers/cards.vala',
  'src/services/parsers/resources.vala',
  'src/services/parsers/trash.vala',
  'src/services/parsers/search.vala',
  'src/services/parsers/ai.vala',
  'src/services/parsers/git.vala',
  'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
  'src/services/api_client/health.vala',
  'src/services/api_client/projects.vala',
  'src/services/api_client/cards.vala',
  'src/services/api_client/scripts.vala',
  'src/services/api_client/resources.vala',
  'src/services/api_client/trash.vala',
  'src/services/github_sharing.vala',
  'src/services/missing_projects.vala',
  'src/services/project_settings.vala',
  'src/services/api_client/github.vala',
  'src/services/api_client/search.vala',
  'src/services/api_client/ai.vala',
  'src/services/api_client/git.vala',
  'src/views/main_window_services.vala',
  'src/views/window.vala',
]

if terminal_backend == 'vte'
  sources += 'src/views/toolbox/terminal_tool_view.vala'
elif terminal_backend == 'windows-external'
  hidden_process_link = [hidden_process_lib]
  sources += [
    'src/services/windows/powershell_discovery.vala',
    'src/services/windows/terminal_session_store.vala',
    'src/services/windows/windows_terminal_launcher.vala',
    'src/controllers/terminal_presenter.vala',
    'src/views/toolbox/terminal_tool_view_windows.vala',
  ]
else
  sources += 'src/views/toolbox/terminal_tool_view_disabled.vala'
endif

windows_resources = []
if host_machine.system() == 'windows'
  windows = import('windows')
  windows_resources = windows.compile_resources(
    'packaging/windows/holder-desktop.rc',
    include_directories: include_directories('packaging/windows'),
    depend_files: files('packaging/windows/Holder.ico'),
  )
endif

executable(
  'holder-desktop',
  ['main.vala', sources, help_resources, windows_resources],
  dependencies: deps,
  vala_args: [
    '--target-glib=2.70',
  ] + calendar_compat_vala_args + terminal_compat_vala_args,
  win_subsystem: 'windows',
  c_args: vala_generated_c_args,
  link_with: hidden_process_link + [open_holder_link, command_capture_lib, qr_code_lib],
  install: true,
)

if get_option('tests')
# Most tests compile only some of the app's sources, where valac would report the methods that the
# other sources call as never used. Writing an internal header tells it that they may be called from
# elsewhere. The app and the app-views tests compile every source, so they keep that check.
test('holder-accessible-runtime-tests', find_program('python3'),
  args: files('tests/accessible_runtime_test.py'))
test('holder-test-tmp-launcher-tests', find_program('python3'),
  args: files('tests/test_tmp_launcher_test.py'))

test_exe = executable(
  'holder-gtk-tests',
  [
    'src/utils/text_utils.vala',
    'tests/text_utils_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tests', test_exe)

editor_whitespace_cleaner_test_exe = executable(
  'holder-gtk-editor-whitespace-cleaner-tests',
  [
    'src/views/editor_whitespace_cleaner.vala',
    'tests/editor_whitespace_cleaner_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-editor-whitespace-cleaner-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-editor-whitespace-cleaner-tests', editor_whitespace_cleaner_test_exe)

editor_text_merger_test_exe = executable(
  'holder-gtk-editor-text-merger-tests',
  [
    'src/views/editor_text_merger.vala',
    'tests/editor_text_merger_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-editor-text-merger-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-editor-text-merger-tests', editor_text_merger_test_exe)

ai_controller_test_exe = executable(
  'holder-gtk-ai-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/ai_run_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/ai_run.vala',
    'src/utils/text_utils.vala',
    'src/models/ai_card_proposal.vala',
    'src/models/ai_connection_proposal.vala',
    'src/models/ai_change_plan.vala',
    'tests/ai_run_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ai-controller-tests', ai_controller_test_exe)

ai_nudge_controller_test_exe = executable(
  'holder-gtk-ai-nudge-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'tests/support/main_controller_harness.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/state/editor_draft_state.vala',
    'src/state/activity_log.vala',
    'src/utils/text_utils.vala',
    'src/controllers/main.vala',
    'src/controllers/backend_session.vala',
    'src/controllers/main_bootstrap.vala',
    'src/controllers/store_sync.vala',
    'src/controllers/main_overview.vala',
    'src/controllers/main_project_flow.vala',
    'src/controllers/main_card_load.vala',
    'src/controllers/projects.vala',
    'src/controllers/cards.vala',
    'src/services/project_overrides.vala',
    'src/controllers/editor_save.vala',
    'src/controllers/search.vala',
    'src/controllers/ai_threads.vala',
    'src/controllers/activity_reducer.vala',
    'src/controllers/ai_nudge.vala',
    'tests/ai_nudge_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-nudge-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ai-nudge-controller-tests', ai_nudge_controller_test_exe)

main_controller_test_exe = executable(
  'holder-gtk-main-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'tests/support/main_controller_harness.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/state/editor_draft_state.vala',
    'src/utils/text_utils.vala',
    'src/controllers/main.vala',
    'src/controllers/backend_session.vala',
    'src/controllers/main_bootstrap.vala',
    'src/controllers/store_sync.vala',
    'src/controllers/main_overview.vala',
    'src/controllers/main_project_flow.vala',
    'src/controllers/main_card_load.vala',
    'src/controllers/projects.vala',
    'src/controllers/cards.vala',
    'src/services/project_overrides.vala',
    'src/controllers/editor_save.vala',
    'src/controllers/search.vala',
    'src/controllers/ai_threads.vala',
    'src/controllers/window_close_guard.vala',
    'src/views/adapters/window_close_host.vala',
    'src/views/adapters/window_recovery_context.vala',
    'tests/main_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-main-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-main-controller-tests', main_controller_test_exe)

editor_save_test_exe = executable(
  'holder-gtk-editor-save-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'tests/support/main_controller_harness.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/state/editor_draft_state.vala',
    'src/utils/text_utils.vala',
    'src/controllers/main.vala',
    'src/controllers/backend_session.vala',
    'src/controllers/main_bootstrap.vala',
    'src/controllers/store_sync.vala',
    'src/controllers/main_overview.vala',
    'src/controllers/main_project_flow.vala',
    'src/controllers/main_card_load.vala',
    'src/controllers/projects.vala',
    'src/controllers/cards.vala',
    'src/services/project_overrides.vala',
    'src/controllers/editor_save.vala',
    'src/controllers/search.vala',
    'src/controllers/ai_threads.vala',
    'tests/editor_save_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-editor-save-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-editor-save-tests', editor_save_test_exe)

main_extracted_controllers_test_exe = executable(
  'holder-gtk-main-extracted-controllers-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'tests/support/main_controller_harness.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/state/editor_draft_state.vala',
    'src/utils/text_utils.vala',
    'src/controllers/main.vala',
    'src/controllers/backend_session.vala',
    'src/controllers/main_bootstrap.vala',
    'src/controllers/store_sync.vala',
    'src/controllers/main_overview.vala',
    'src/controllers/main_project_flow.vala',
    'src/controllers/main_card_load.vala',
    'src/controllers/projects.vala',
    'src/controllers/cards.vala',
    'src/services/project_overrides.vala',
    'src/controllers/editor_save.vala',
    'src/controllers/search.vala',
    'src/controllers/ai_threads.vala',
    'tests/main_extracted_controllers_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-main-extracted-controllers-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-main-extracted-controllers-tests', main_extracted_controllers_test_exe)

selection_controller_test_exe = executable(
  'holder-gtk-selection-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'tests/support/main_controller_harness.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/state/editor_draft_state.vala',
    'src/utils/text_utils.vala',
    'src/controllers/main.vala',
    'src/controllers/backend_session.vala',
    'src/controllers/main_bootstrap.vala',
    'src/controllers/store_sync.vala',
    'src/controllers/main_overview.vala',
    'src/controllers/main_project_flow.vala',
    'src/controllers/main_card_load.vala',
    'src/controllers/projects.vala',
    'src/controllers/cards.vala',
    'src/services/project_overrides.vala',
    'src/controllers/editor_save.vala',
    'src/controllers/search.vala',
    'src/controllers/ai_threads.vala',
    'src/controllers/selection.vala',
    'tests/selection_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-selection-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-selection-controller-tests', selection_controller_test_exe)

editor_recovery_draft_service_test_exe = executable(
  'holder-gtk-editor-recovery-draft-service-tests',
  [
    'src/services/editor_recovery_draft_service.vala',
    'tests/editor_recovery_draft_service_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-editor-recovery-draft-service-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-editor-recovery-draft-service-tests', editor_recovery_draft_service_test_exe)

git_sync_controller_test_exe = executable(
  'holder-gtk-git-sync-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/git_sync_service.vala',
    'src/controllers/git_sync_outcomes.vala',
    'src/controllers/git_sync.vala',
    'tests/git_sync_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-git-sync-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [command_capture_lib],
  install: false,
)

test('holder-gtk-git-sync-controller-tests', git_sync_controller_test_exe)

git_sync_presenter_test_exe = executable(
  'holder-gtk-git-sync-presenter-tests',
  [
    'src/models/activity_details.vala',
    'src/models/git.vala',
    'src/models/project.vala',
    'src/controllers/git_sync_presenter.vala',
    'tests/git_sync_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-git-sync-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-git-sync-presenter-tests', git_sync_presenter_test_exe)

git_sync_rules_test_exe = executable(
  'holder-gtk-git-sync-rules-tests',
  [
    'src/models/activity_details.vala',
    'src/models/git.vala',
    'src/models/project.vala',
    'src/controllers/git_sync_outcomes.vala',
    'tests/git_sync_rules_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-git-sync-rules-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-git-sync-rules-tests', git_sync_rules_test_exe)

resources_controller_test_exe = executable(
  'holder-gtk-resources-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'src/controllers/resources.vala',
    'tests/resources_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-resources-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-resources-controller-tests', resources_controller_test_exe)

resources_service_test_exe = executable(
  'holder-gtk-resources-service-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'tests/resources_service_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-resources-service-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-resources-service-tests', resources_service_test_exe)

connections_controller_test_exe = executable(
  'holder-gtk-connections-controller-tests',
  [
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'tests/connections_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-controller-tests', connections_controller_test_exe)

connections_tool_view_test_exe = executable(
  'holder-gtk-connections-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/startup_watch.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/utils/text_utils.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_refresh_planner.vala',
    'src/controllers/connections_empty_state.vala',
    'src/controllers/connections_add_link.vala',
    'src/controllers/connections_relations_presenter.vala',
    'src/controllers/connections_board_presenter.vala',
    'src/controllers/connections_board_geometry.vala',
    'src/controllers/connections_board_builder.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/controllers/internal_link.vala',
  'src/controllers/card_suggestions.vala',
    'src/views/ai_panel/narrow_layout.vala',
    'src/views/toolbox/connections_tool_view.vala',
    'src/views/components/signal_scope.vala',
    'tests/support/connections_view_support.vala',
    'tests/connections_tool_view_relations_test.vala',
    'tests/connections_tool_view_addlink_test.vala',
    'tests/connections_tool_view_board_test.vala',
    'tests/connections_tool_view_test.vala',
    'tests/connections_tool_view_mentions_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [startup_watch_lib],
  install: false,
)

test('holder-gtk-connections-tool-view-tests', connections_tool_view_test_exe)

connections_refresh_planner_test_exe = executable(
  'holder-gtk-connections-refresh-planner-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_refresh_planner.vala',
    'tests/connections_refresh_planner_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-refresh-planner-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-refresh-planner-tests', connections_refresh_planner_test_exe)

connections_empty_state_test_exe = executable(
  'holder-gtk-connections-empty-state-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_empty_state.vala',
    'tests/connections_empty_state_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-empty-state-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-empty-state-tests', connections_empty_state_test_exe)

connections_add_link_test_exe = executable(
  'holder-gtk-connections-add-link-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_add_link.vala',
    'tests/connections_add_link_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-add-link-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-add-link-tests', connections_add_link_test_exe)

connections_relations_presenter_test_exe = executable(
  'holder-gtk-connections-relations-presenter-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_relations_presenter.vala',
    'tests/connections_relations_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-relations-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-relations-presenter-tests', connections_relations_presenter_test_exe)

connections_board_presenter_test_exe = executable(
  'holder-gtk-connections-board-presenter-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_board_presenter.vala',
    'tests/connections_board_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-board-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-board-presenter-tests', connections_board_presenter_test_exe)

terminal_controller_test_exe = executable(
  'holder-gtk-terminal-controller-tests',
  [
    'src/controllers/terminal.vala',
    'tests/terminal_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-terminal-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-terminal-controller-tests', terminal_controller_test_exe)

powershell_transcript_test_exe = executable(
  'holder-gtk-powershell-transcript-tests',
  [
    'src/models/terminal_session.vala',
    'src/services/powershell_transcript.vala',
    'tests/powershell_transcript_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-powershell-transcript-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-powershell-transcript-tests', powershell_transcript_test_exe)

windows_terminal_services_test_exe = executable(
  'holder-gtk-windows-terminal-services-tests',
  [
    'src/models/terminal_session.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/powershell_transcript.vala',
    'src/services/windows/powershell_discovery.vala',
    'src/services/windows/terminal_session_store.vala',
    'src/services/windows/windows_terminal_launcher.vala',
    'tests/windows_terminal_services_test.vala',
  ],
  dependencies: [
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-windows-terminal-services-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [hidden_process_lib],
  install: false,
)

test('holder-gtk-windows-terminal-services-tests', windows_terminal_services_test_exe)

terminal_presenter_test_exe = executable(
  'holder-gtk-terminal-presenter-tests',
  [
    'src/models/terminal_session.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/powershell_transcript.vala',
    'src/services/windows/powershell_discovery.vala',
    'src/controllers/terminal_presenter.vala',
    'tests/terminal_presenter_test.vala',
  ],
  dependencies: [
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-terminal-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [hidden_process_lib],
  install: false,
)

test('holder-gtk-terminal-presenter-tests', terminal_presenter_test_exe)

windows_terminal_tool_view_test_exe = executable(
  'holder-gtk-windows-terminal-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/startup_watch.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/models/terminal_session.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/powershell_transcript.vala',
    'src/services/windows/powershell_discovery.vala',
    'src/services/windows/terminal_session_store.vala',
    'src/services/windows/windows_terminal_launcher.vala',
    'src/controllers/terminal_presenter.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/adapters/windows_monospace.vala',
    'src/views/toolbox/terminal_tool_view_windows.vala',
    'tests/windows_terminal_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-windows-terminal-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [hidden_process_lib, startup_watch_lib],
  install: false,
)

# GLib's TAP output names a case only after it finishes. Include start records
# on Windows so Meson's timeout log can identify the case that was running.
test(
  'holder-gtk-windows-terminal-tool-view-tests',
  windows_terminal_tool_view_test_exe,
  args: host_machine.system() == 'windows' ? ['--debug-log'] : [],
)

git_sync_service_test_exe = executable(
  'holder-gtk-git-sync-service-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/git_sync_service.vala',
    'tests/git_sync_service_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-git-sync-service-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [command_capture_lib],
  install: false,
)

test('holder-gtk-git-sync-service-tests', git_sync_service_test_exe)

ai_catalog_controller_test_exe = executable(
  'holder-gtk-ai-catalog-controller-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/ai_catalog.vala',
    'tests/ai_catalog_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-catalog-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ai-catalog-controller-tests', ai_catalog_controller_test_exe)

ai_config_presenter_test_exe = executable(
  'holder-gtk-ai-config-presenter-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/ai_config_presenter.vala',
    'src/controllers/ai_config_drafts.vala',
    'tests/ai_config_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-config-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ai-config-presenter-tests', ai_config_presenter_test_exe)

flowboard_controller_test_exe = executable(
  'holder-gtk-flowboard-controller-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/flowboard.vala',
    'tests/flowboard_controller_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-flowboard-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-flowboard-controller-tests', flowboard_controller_test_exe)

sidebar_data_renderer_test_exe = executable(
  'holder-gtk-sidebar-data-renderer-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/sidebar_data_renderer.vala',
    'tests/sidebar_data_renderer_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-sidebar-data-renderer-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-sidebar-data-renderer-tests', sidebar_data_renderer_test_exe)

local_info_controller_test_exe = executable(
  'holder-gtk-local-info-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/utils/text_utils.vala',
    'src/controllers/local_info.vala',
    'tests/local_info_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-local-info-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-local-info-controller-tests', local_info_controller_test_exe)

local_info_flow_controller_test_exe = executable(
  'holder-gtk-local-info-flow-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/utils/text_utils.vala',
    'src/controllers/local_info.vala',
    'src/controllers/local_info_flow.vala',
    'tests/local_info_flow_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-local-info-flow-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-local-info-flow-controller-tests', local_info_flow_controller_test_exe)

api_client_test_exe = executable(
  'holder-gtk-api-client-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-tests', api_client_test_exe)

api_client_ai_test_exe = executable(
  'holder-gtk-api-client-ai-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_ai_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-ai-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-ai-tests', api_client_ai_test_exe)

api_client_health_test_exe = executable(
  'holder-gtk-api-client-health-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_health_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-health-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-health-tests', api_client_health_test_exe)

api_client_search_test_exe = executable(
  'holder-gtk-api-client-search-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_search_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-search-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-search-tests', api_client_search_test_exe)

api_client_trash_test_exe = executable(
  'holder-gtk-api-client-trash-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_trash_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-trash-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-trash-tests', api_client_trash_test_exe)

api_client_github_test_exe = executable(
  'holder-gtk-api-client-github-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_github_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-github-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-github-tests', api_client_github_test_exe)

api_client_scripts_test_exe = executable(
  'holder-gtk-api-client-scripts-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_scripts_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-scripts-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-scripts-tests', api_client_scripts_test_exe)

api_client_resources_test_exe = executable(
  'holder-gtk-api-client-resources-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_resources_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-resources-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-resources-tests', api_client_resources_test_exe)

api_client_projects_test_exe = executable(
  'holder-gtk-api-client-projects-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_projects_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-projects-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-projects-tests', api_client_projects_test_exe)

api_client_cards_test_exe = executable(
  'holder-gtk-api-client-cards-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_cards_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-cards-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-cards-tests', api_client_cards_test_exe)

api_client_git_test_exe = executable(
  'holder-gtk-api-client-git-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_git_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-git-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-git-tests', api_client_git_test_exe)

api_client_ai_stream_test_exe = executable(
  'holder-gtk-api-client-ai-stream-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_ai_stream_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-ai-stream-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-ai-stream-tests', api_client_ai_stream_test_exe)

presence_stream_test_exe = executable(
  'holder-gtk-presence-stream-tests',
  [
    holder_config,
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'src/services/presence_stream.vala',
    'tests/presence_stream_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-presence-stream-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-presence-stream-tests', presence_stream_test_exe)

backend_ensure_test_exe = executable(
  'holder-gtk-backend-ensure-tests',
  [
    holder_config,
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'src/services/backend_ensure.vala',
    'tests/backend_ensure_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-backend-ensure-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [command_capture_lib],
  install: false,
)

test('holder-gtk-backend-ensure-tests', backend_ensure_test_exe)

bundle_environment_test_exe = executable(
  'holder-gtk-bundle-environment-tests',
  [
    holder_config,
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'src/services/bundle_environment.vala',
    'tests/bundle_environment_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-bundle-environment-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  link_with: [command_capture_lib],
  install: false,
)

test('holder-gtk-bundle-environment-tests', bundle_environment_test_exe)

api_client_transport_test_exe = executable(
  'holder-gtk-api-client-transport-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_transport_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-transport-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-transport-tests', api_client_transport_test_exe)

api_client_core_test_exe = executable(
  'holder-gtk-api-client-core-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/api_client_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'src/services/parsers/projects.vala',
    'src/services/parsers/cards.vala',
    'src/services/parsers/resources.vala',
    'src/services/parsers/trash.vala',
    'src/services/parsers/search.vala',
    'src/services/parsers/ai.vala',
    'src/services/parsers/git.vala',
    'src/services/api_client/core.vala',
    'src/services/api_client/transport.vala',
    'src/services/api_client/ai_stream.vala',
    'src/services/api_client/health.vala',
    'src/services/api_client/projects.vala',
    'src/services/api_client/cards.vala',
    'src/services/api_client/scripts.vala',
    'src/services/api_client/resources.vala',
    'src/services/api_client/trash.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/api_client/github.vala',
    'src/services/api_client/search.vala',
    'src/services/api_client/ai.vala',
    'src/services/api_client/git.vala',
    'tests/api_client_core_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-api-client-core-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-api-client-core-tests', api_client_core_test_exe)

discovery_test_exe = executable(
  'holder-gtk-discovery-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/discovery.vala',
    'tests/discovery_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-discovery-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-discovery-tests', discovery_test_exe)

ui_adapters_test_exe = executable(
  'holder-gtk-ui-adapters-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/ui_adapters.vala',
    'tests/ui_adapters_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ui-adapters-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ui-adapters-tests', ui_adapters_test_exe)

app_settings_test_exe = executable(
  'holder-gtk-app-settings-tests',
  [
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'tests/app_settings_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-app-settings-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-app-settings-tests', app_settings_test_exe)

update_check_test_exe = executable(
  'holder-gtk-update-check-tests',
  [
    holder_config,
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/update_check.vala',
    'tests/update_check_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('libadwaita-1'),
    dependency('gee-0.8'),
    dependency('libsoup-3.0'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-update-check-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-update-check-tests', update_check_test_exe)

window_geometry_test_exe = executable(
  'holder-gtk-window-geometry-tests',
  [
    'src/controllers/window_geometry.vala',
    'tests/window_geometry_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-geometry-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-geometry-tests', window_geometry_test_exe)

workspace_layout_test_exe = executable(
  'holder-gtk-workspace-layout-tests',
  [
    'src/controllers/workspace_layout.vala',
    'tests/workspace_layout_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-workspace-layout-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-workspace-layout-tests', workspace_layout_test_exe)

panel_width_tracker_test_exe = executable(
  'holder-gtk-panel-width-tracker-tests',
  [
    'src/controllers/workspace_layout.vala',
    'src/controllers/panel_width_tracker.vala',
    'tests/panel_width_tracker_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-panel-width-tracker-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-panel-width-tracker-tests', panel_width_tracker_test_exe)

main_key_test_exe = executable(
  'holder-gtk-main-key-tests',
  [
    holder_config,
    'src/utils/main_key.vala',
    'tests/main_key_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-main-key-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-main-key-tests', main_key_test_exe)

markdown_key_map_test_exe = executable(
  'holder-gtk-markdown-key-map-tests',
  [
    'src/controllers/markdown_editing.vala',
    'src/controllers/markdown_key_map.vala',
    'src/controllers/markdown_selection.vala',
    'tests/markdown_key_map_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-markdown-key-map-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-markdown-key-map-tests', markdown_key_map_test_exe)

asset_preview_test_exe = executable(
  'holder-gtk-asset-preview-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/asset_cache.vala',
    'src/controllers/asset_preview.vala',
    'tests/asset_preview_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-asset-preview-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-asset-preview-tests', asset_preview_test_exe)

asset_preview_pane_test_exe = executable(
  'holder-gtk-asset-preview-pane-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/asset_preview.vala',
    'src/controllers/asset_preview_presenter.vala',
    'src/views/asset_preview_pane.vala',
    'tests/asset_preview_pane_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('poppler-glib'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-asset-preview-pane-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

pdf_search_demo = meson.project_source_root() / '../../../daemon/docs/pdf-demonstrations/langlois-seignobos-historical-method-1899.pdf'
test('holder-gtk-asset-preview-pane-tests', asset_preview_pane_test_exe,
     env: ['HOLDER_PDF_SEARCH_DEMO=' + pdf_search_demo])

tool_scope_presenter_test_exe = executable(
  'holder-gtk-tool-scope-presenter-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/controllers/tool_scope_presenter.vala',
    'tests/tool_scope_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tool-scope-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tool-scope-presenter-tests', tool_scope_presenter_test_exe)

resource_draft_test_exe = executable(
  'holder-gtk-resource-draft-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'src/controllers/resources.vala',
    'src/controllers/resource_draft.vala',
    'tests/resource_draft_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-resource-draft-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-resource-draft-tests', resource_draft_test_exe)

resources_presenter_test_exe = executable(
  'holder-gtk-resources-presenter-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'src/controllers/resources.vala',
    'src/controllers/resources_presenter.vala',
    'tests/resources_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-resources-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-resources-presenter-tests', resources_presenter_test_exe)

storage_locations_test_exe = executable(
  'holder-gtk-storage-locations-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/storage_api_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'src/controllers/resources.vala',
    'src/controllers/storage_location_draft.vala',
    'src/controllers/storage_locations.vala',
    'src/controllers/storage_location_presenter.vala',
    'tests/storage_locations_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-storage-locations-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-storage-locations-tests', storage_locations_test_exe)

google_drive_connect_test_exe = executable(
  'holder-gtk-google-drive-connect-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/storage_api_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'src/controllers/resources.vala',
    'src/services/uri_launcher.vala',
    'src/controllers/storage_location_draft.vala',
    'src/controllers/storage_locations.vala',
    'src/controllers/google_drive_connect.vala',
    'tests/google_drive_connect_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-google-drive-connect-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-google-drive-connect-tests', google_drive_connect_test_exe)

flowboard_presenter_test_exe = executable(
  'holder-gtk-flowboard-presenter-tests',
  [
    'src/models/flowboard.vala',
    'src/utils/text_utils.vala',
    'src/controllers/flowboard_presenter.vala',
    'tests/flowboard_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-flowboard-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-flowboard-presenter-tests', flowboard_presenter_test_exe)

editor_navigation_resolver_test_exe = executable(
  'holder-gtk-editor-navigation-resolver-tests',
  [
    'src/models/project.vala',
    'src/models/card.vala',
    'src/controllers/internal_link.vala',
    'src/controllers/tag_navigation.vala',
    'src/controllers/markdown_links.vala',
    'src/controllers/markdown_resource_images.vala',
    'src/controllers/editor_navigation_resolver.vala',
    'tests/editor_navigation_resolver_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-editor-navigation-resolver-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-editor-navigation-resolver-tests', editor_navigation_resolver_test_exe)

dialog_text_presenter_test_exe = executable(
  'holder-gtk-dialog-text-presenter-tests',
  [
    'src/controllers/dialog_text_presenter.vala',
    'tests/dialog_text_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-dialog-text-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-dialog-text-presenter-tests', dialog_text_presenter_test_exe)

window_feedback_format_test_exe = executable(
  'holder-gtk-window-feedback-format-tests',
  [
    'src/models/activity_details.vala',
    'src/controllers/window_feedback_format.vala',
    'tests/window_feedback_format_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-feedback-format-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-feedback-format-tests', window_feedback_format_test_exe)

# WorkspacePane, ToolboxPane and MainController are compiled alone by dozens of other test targets;
# tests/window_activity_feedback_test.vala carries lightweight local stand-ins for them instead of
# linking the real workspace_pane.vala/toolbox.vala/main.vala.
window_activity_feedback_test_exe = executable(
  'holder-gtk-window-activity-feedback-tests',
  [
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/ai.vala',
    'src/models/activity_details.vala',
    'src/state/activity_log.vala',
    'src/controllers/activity_log.vala',
    'src/controllers/window_feedback_format.vala',
    'src/views/adapters/window_activity_feedback.vala',
    'tests/window_activity_feedback_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-activity-feedback-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-activity-feedback-tests', window_activity_feedback_test_exe)

app_transition_test_exe = executable(
  'holder-gtk-app-transition-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/state/app_state.vala',
    'src/controllers/app_transition.vala',
    'tests/app_transition_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-app-transition-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-app-transition-tests', app_transition_test_exe)

app_state_test_exe = executable(
  'holder-gtk-app-state-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/state/app_state.vala',
    'tests/app_state_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-app-state-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-app-state-tests', app_state_test_exe)

editor_draft_state_test_exe = executable(
  'holder-gtk-editor-draft-state-tests',
  [
    'src/models/card.vala',
    'src/state/editor_draft_state.vala',
    'tests/editor_draft_state_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-editor-draft-state-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-editor-draft-state-tests', editor_draft_state_test_exe)

selection_transition_test_exe = executable(
  'holder-gtk-selection-transition-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/state/app_state.vala',
    'src/controllers/app_transition.vala',
    'src/controllers/selection_transition.vala',
    'tests/selection_transition_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-selection-transition-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-selection-transition-tests', selection_transition_test_exe)

selection_intent_test_exe = executable(
  'holder-gtk-selection-intent-tests',
  [
    'src/controllers/selection_intent.vala',
    'tests/selection_intent_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-selection-intent-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-selection-intent-tests', selection_intent_test_exe)

selection_intent_orchestrator_test_exe = executable(
  'holder-gtk-selection-intent-orchestrator-tests',
  [
    'src/controllers/selection_intent_orchestrator.vala',
    'tests/selection_intent_orchestrator_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-selection-intent-orchestrator-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-selection-intent-orchestrator-tests', selection_intent_orchestrator_test_exe)

activity_log_controller_test_exe = executable(
  'holder-gtk-activity-log-controller-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/state/activity_log.vala',
    'src/controllers/activity_log.vala',
    'tests/activity_log_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-activity-log-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-activity-log-controller-tests', activity_log_controller_test_exe)

activity_reducer_test_exe = executable(
  'holder-gtk-activity-reducer-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/state/activity_log.vala',
    'src/controllers/activity_reducer.vala',
    'tests/activity_reducer_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-activity-reducer-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-activity-reducer-tests', activity_reducer_test_exe)

ai_panel_event_orchestrator_test_exe = executable(
  'holder-gtk-ai-panel-event-orchestrator-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/ai_panel_event_orchestrator.vala',
    'src/models/ai_card_proposal.vala',
    'src/models/ai_connection_proposal.vala',
    'src/models/ai_change_plan.vala',
    'tests/ai_panel_event_orchestrator_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-panel-event-orchestrator-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ai-panel-event-orchestrator-tests', ai_panel_event_orchestrator_test_exe)

card_append_test_exe = executable(
  'holder-gtk-card-append-tests',
  [
    'src/controllers/card_append.vala',
    'tests/card_append_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-card-append-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-card-append-tests', card_append_test_exe)

explorer_selection_test_exe = executable(
  'holder-gtk-explorer-selection-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/explorer_selection.vala',
    'tests/explorer_selection_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('gtk4'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-explorer-selection-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-explorer-selection-tests', explorer_selection_test_exe)

find_replace_test_exe = executable(
  'holder-gtk-find-replace-tests',
  [
    'src/controllers/find_replace_ops.vala',
    'src/controllers/find_replace.vala',
    'tests/find_replace_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-find-replace-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-find-replace-tests', find_replace_test_exe)

window_find_replace_ops_test_exe = executable(
  'holder-gtk-window-find-replace-ops-tests',
  [
    'src/controllers/find_replace_ops.vala',
    'src/views/adapters/window_find_replace_ops.vala',
    'tests/window_find_replace_ops_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-find-replace-ops-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-find-replace-ops-tests', window_find_replace_ops_test_exe)

search_selection_test_exe = executable(
  'holder-gtk-search-selection-tests',
  [
    'src/controllers/search_selection.vala',
    'tests/search_selection_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gtk4'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-search-selection-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-search-selection-tests', search_selection_test_exe)

selection_request_test_exe = executable(
  'holder-gtk-selection-request-tests',
  [
    'src/controllers/selection_request.vala',
    'tests/selection_request_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gtk4'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-selection-request-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-selection-request-tests', selection_request_test_exe)

share_controller_test_exe = executable(
  'holder-gtk-share-controller-tests',
  [
    'src/services/uri_launcher.vala',
    'src/controllers/share.vala',
    'tests/share_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-share-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-share-controller-tests', share_controller_test_exe)

tool_help_test_exe = executable(
  'holder-gtk-tool-help-tests',
  [
    'src/controllers/tool_help.vala',
    'tests/tool_help_test.vala',
    help_resources,
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tool-help-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tool-help-tests', tool_help_test_exe)

internal_link_test_exe = executable(
  'holder-gtk-internal-link-tests',
  [
    'src/controllers/internal_link.vala',
    'tests/internal_link_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-internal-link-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-internal-link-tests', internal_link_test_exe)

markdown_editing_test_exe = executable(
  'holder-gtk-markdown-editing-tests',
  [
    'src/controllers/markdown_editing.vala',
    'tests/markdown_editing_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-markdown-editing-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-markdown-editing-tests', markdown_editing_test_exe)

markdown_links_test_exe = executable(
  'holder-gtk-markdown-links-tests',
  [
    'src/controllers/markdown_links.vala',
    'tests/markdown_links_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-markdown-links-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-markdown-links-tests', markdown_links_test_exe)

web_link_test_exe = executable(
  'holder-gtk-web-link-tests',
  [
    'src/controllers/markdown_links.vala',
    'src/controllers/web_link.vala',
    'tests/web_link_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-web-link-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-web-link-tests', web_link_test_exe)

markdown_resource_images_test_exe = executable(
  'holder-gtk-markdown-resource-images-tests',
  [
    'src/models/project.vala',
    'src/controllers/markdown_resource_images.vala',
    'src/controllers/editor_spellcheck.vala',
    'src/controllers/inline_image_decoration_plan.vala',
    'src/views/inline_resource_image_renderer.vala',
    'tests/markdown_resource_images_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('libspelling-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-markdown-resource-images-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

markdown_resource_images_test_env = environment()
markdown_resource_images_test_env.set(
  'HOLDER_MARKDOWN_LANGUAGE_DIR',
  meson.project_source_root() / 'data' / 'gtksourceview-5' / 'language-specs',
)
if host_machine.system() not in ['darwin', 'linux']
  markdown_resource_images_test_env.set('GTK_A11Y', 'none')
endif
test(
  'holder-gtk-markdown-resource-images-tests',
  markdown_resource_images_test_exe,
  env: markdown_resource_images_test_env,
)

inline_resource_image_renderer_test_exe = executable(
  'holder-gtk-inline-resource-image-renderer-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/asset_cache.vala',
    'src/controllers/markdown_resource_images.vala',
    'src/controllers/inline_image_decoration_plan.vala',
    'src/controllers/inline_image_refresh.vala',
    'src/views/inline_resource_image_renderer.vala',
    'src/views/adapters/window_inline_image_sink.vala',
    'tests/inline_resource_image_renderer_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-inline-resource-image-renderer-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

inline_resource_image_renderer_test_env = environment()
if host_machine.system() not in ['darwin', 'linux']
  inline_resource_image_renderer_test_env.set('GTK_A11Y', 'none')
endif
test(
  'holder-gtk-inline-resource-image-renderer-tests',
  inline_resource_image_renderer_test_exe,
  env: inline_resource_image_renderer_test_env,
)

holder_markdown_language_test_exe = executable(
  'holder-gtk-holder-markdown-language-tests',
  [
    'tests/holder_markdown_language_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
  ],
  vala_args: [
    '--target-glib=2.70',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

holder_markdown_language_test_env = environment()
holder_markdown_language_test_env.set(
  'HOLDER_MARKDOWN_LANGUAGE_DIR',
  meson.project_source_root() / 'data' / 'gtksourceview-5' / 'language-specs',
)

test(
  'holder-gtk-holder-markdown-language-tests',
  holder_markdown_language_test_exe,
  env: holder_markdown_language_test_env,
)

project_create_test_exe = executable(
  'holder-gtk-project-create-tests',
  [
    'src/controllers/project_create.vala',
    'tests/project_create_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-project-create-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-project-create-tests', project_create_test_exe)

window_feedback_orchestrator_test_exe = executable(
  'holder-gtk-window-feedback-orchestrator-tests',
  [
    'src/controllers/window_feedback_orchestrator.vala',
    'tests/window_feedback_orchestrator_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-feedback-orchestrator-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-feedback-orchestrator-tests', window_feedback_orchestrator_test_exe)

window_event_binders_test_exe = executable(
  'holder-gtk-window-event-binders-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/state/app_state.vala',
    'src/controllers/project_create.vala',
    'src/controllers/flowboard.vala',
    'src/controllers/app_transition.vala',
    'src/controllers/selection_transition.vala',
    'src/controllers/window_flowboard_event_binder.vala',
    'src/views/adapters/window_sidebar_events.vala',
    'src/views/adapters/window_selection_editor_events.vala',
    'src/views/adapters/window_lifecycle_events.vala',
    'src/views/adapters/window_workspace_events.vala',
    'src/views/adapters/window_state_events.vala',
    'tests/window_event_binders_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-event-binders-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-event-binders-tests', window_event_binders_test_exe)

main_signal_binder_test_exe = executable(
  'holder-gtk-main-signal-binder-tests',
  [
    'tests/support/ai_run_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/main_signal_binder.vala',
    'tests/main_signal_binder_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-main-signal-binder-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-main-signal-binder-tests', main_signal_binder_test_exe)

toolbox_event_orchestrator_test_exe = executable(
  'holder-gtk-toolbox-event-orchestrator-tests',
  [
    'src/models/project.vala',
    'src/models/activity_details.vala',
    'src/controllers/toolbox_event_orchestrator.vala',
    'tests/toolbox_event_orchestrator_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-toolbox-event-orchestrator-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-toolbox-event-orchestrator-tests', toolbox_event_orchestrator_test_exe)

window_action_binder_test_exe = executable(
  'holder-gtk-window-action-binder-tests',
  [
    'src/controllers/window_action_binder.vala',
    'tests/window_action_binder_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-action-binder-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-action-binder-tests', window_action_binder_test_exe)

dialog_adapters_test_exe = executable(
  'holder-gtk-dialog-adapters-tests',
  [
    holder_config,
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/update_check.vala',
    'src/services/uri_launcher.vala',
    'src/services/print_service.vala',
    'src/controllers/recovery_dialog_ops.vala',
    'src/controllers/dialog_text_presenter.vala',
    'src/views/adapters/file_picker.vala',
    'src/views/adapters/update_dialog.vala',
    'src/views/adapters/card_action_dialog.vala',
    'src/views/adapters/repository_lock_dialog.vala',
    'src/views/adapters/project_create_dialog.vala',
    'src/views/adapters/recovery_dialog.vala',
    'src/views/components/signal_scope.vala',
    'src/views/adapters/print_ui.vala',
    'tests/dialog_adapters_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-dialog-adapters-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-dialog-adapters-tests', dialog_adapters_test_exe)

# This target does not link the real window.vala, toolbox.vala, workspace_pane.vala or sidebar.vala:
# tests/window_event_endpoints_test.vala carries its own copies of the interfaces
# window_event_endpoints.vala's (and window_local_info.vala's) classes implement (taken verbatim from
# the controller files that declare them) and lightweight stand-ins for MainWindow/MainController/
# ToolboxPane/WorkspacePane/SidebarPane, since both adapters are pure signal-forwarding glue between
# those and only need their public shape.
window_event_endpoints_test_exe = executable(
  'holder-gtk-window-event-endpoints-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/views/adapters/window_event_endpoints.vala',
    'src/views/adapters/window_local_info.vala',
    'tests/window_event_endpoints_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-event-endpoints-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-event-endpoints-tests', window_event_endpoints_test_exe)

recovery_ui_test_exe = executable(
  'holder-gtk-recovery-ui-tests',
  [
    'src/controllers/recovery_dialog_ops.vala',
    'src/controllers/recovery_ui.vala',
    'tests/recovery_ui_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-recovery-ui-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-recovery-ui-tests', recovery_ui_test_exe)

flowboard_context_test_exe = executable(
  'holder-gtk-flowboard-context-tests',
  [
    'src/controllers/flowboard_context.vala',
    'tests/flowboard_context_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-flowboard-context-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-flowboard-context-tests', flowboard_context_test_exe)

sidebar_selection_renderer_test_exe = executable(
  'holder-gtk-sidebar-selection-renderer-tests',
  [
    'src/controllers/sidebar_selection_renderer.vala',
    'tests/sidebar_selection_renderer_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gtk4'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-sidebar-selection-renderer-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-sidebar-selection-renderer-tests', sidebar_selection_renderer_test_exe)

toolbox_nav_models_test_exe = executable(
  'holder-gtk-toolbox-nav-models-tests',
  [
    'src/models/toolbox_nav.vala',
    'tests/toolbox_nav_models_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-toolbox-nav-models-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-toolbox-nav-models-tests', toolbox_nav_models_test_exe)

models_test_exe = executable(
  'holder-gtk-models-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'tests/models_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-models-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-models-tests', models_test_exe)

app_test_exe = executable(
  'holder-gtk-app-tests',
  [
    'src/utils/main_key.vala',
    holder_config,
    'src/app.vala',
    'tests/app_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gtk4'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-app-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

# Startup fixtures exercise local icon themes, independently of the session's
# desktop portals (which may reject GLib's short-lived test subprocesses).
app_test_env = environment()
if gtk_dep.version().version_compare('>=4.18')
  app_test_env.set('GDK_DEBUG', 'no-portals')
endif
test('holder-gtk-app-tests', app_test_exe, env: app_test_env)

# The app's own views (the window, its workspace, the toolbox and their adapters) build on nearly
# every other part of the app, so their tests are one program built from the app's sources.
app_views_test_sources = [
  'tests/support/test_utils.vala',
  'tests/support/main_controller_fakes.vala',
  'tests/support/main_controller_harness.vala',
  'tests/support/storage_api_fakes.vala',
  'tests/app_views/harness.vala',
  'tests/app_views/editor_renderer_test.vala',
  'tests/app_views/internal_link_navigator_test.vala',
  'tests/app_views/toolbox_test.vala',
  'tests/app_views/github_sharing_test.vala',
  'tests/app_views/keep_safe_dialog_test.vala',
  'tests/app_views/recovery_file_dialog_test.vala',
  'tests/app_views/sync_overview_test.vala',
  'tests/app_views/missing_projects_test.vala',
  'tests/app_views/add_device_test.vala',
  'tests/app_views/card_titles_test.vala',
  'tests/app_views/overrides_settings_test.vala',
  'tests/app_views/workspace_pane_test.vala',
  'tests/app_views/about_dialog_test.vala',
  'tests/app_views/project_places_test.vala',
  'tests/app_views/project_sync_test.vala',
  'tests/app_views/window_test.vala',
  'tests/support/dialog_frames.vala',
  'tests/app_views/lifetime_test.vala',
  'tests/app_views/main.vala',
]
app_views_test_vala_args = []
if terminal_backend == 'vte'
  app_views_test_sources += 'tests/app_views/terminal_tool_view_test.vala'
  app_views_test_vala_args += ['--define=HOLDER_TERMINAL_VTE']
endif
app_views_test_exe = executable(
  'holder-gtk-app-views-tests',
  [sources, help_resources, app_views_test_sources],
  dependencies: deps,
  vala_args: [
    '--target-glib=2.70',
  ] + calendar_compat_vala_args + terminal_compat_vala_args + app_views_test_vala_args,
  c_args: vala_generated_c_args,
  link_with: hidden_process_link + [command_capture_lib, qr_code_lib],
  install: false,
)

app_views_test_env = environment()
app_views_test_env.set('HOLDER_PDF_SEARCH_DEMO', pdf_search_demo)
# Installed, the app's Markdown language is among the data directories; the tests point at the source.
app_views_test_env.set(
  'HOLDER_MARKDOWN_LANGUAGE_DIR',
  meson.project_source_root() / 'data' / 'gtksourceview-5' / 'language-specs',
)
app_views_test_env.set('HOLDER_CODE_EXAMPLES', meson.project_source_root() / 'tests' / 'fixtures' / 'code-examples.md')
if host_machine.system() not in ['darwin', 'linux']
  app_views_test_env.set('GTK_A11Y', 'none')
endif
# Like the app tests: keep GTK off the desktop portals, which the window would otherwise start.
if gtk_dep.version().version_compare('>=4.18')
  app_views_test_env.set('GDK_DEBUG', 'no-portals')
endif
# Keep one build of the app, with separate processes and timeouts for its test groups.
app_views_test_groups = {
  'editor-renderer': '/app_views/editor_renderer',
  'internal-link-navigator': '/app_views/internal_link_navigator',
  'toolbox': '/app_views/toolbox',
  'github-sharing': '/app_views/github_sharing',
  'missing-projects': '/app_views/missing_projects',
  'add-device': '/app_views/add_device',
  'card-titles': '/app_views/card_titles',
  'keep-project-safe': '/app_views/keep_safe',
  'workspace': '/app_views/workspace',
  'about': '/app_views/about',
  'project-places': '/app_views/project_places',
  'project-sync': '/app_views/project_sync',
  'window': '/app_views/window',
  'window-documents': '/app_views/document_window',
  'conflict-discard-draft': '/app_views/conflict_comparison/discard_draft',
  'conflict-keep-original': '/app_views/conflict_comparison/keep_original',
  'conflict-save-result': '/app_views/conflict_comparison/save_result',
  'conflict-open-copy': '/app_views/conflict_comparison/open_copy',
  'conflict-stale-cleanup': '/app_views/conflict_comparison/stale_cleanup',
  'conflict-trash-copy': '/app_views/conflict_comparison/trash_copy',
  'conflict-keep-other': '/app_views/conflict_comparison/keep_other',
  'conflict-keep-both': '/app_views/conflict_comparison/keep_both',
  'keep-safe': '/app-views/keep-safe',
  'overrides': '/app-views/overrides',
  'recovery-file': '/app-views/recovery-file',
  # GLib leaves out whatever is a level deeper, so it needs its own.
  'sync-overview': '/app-views/keep-safe/overview',
  'lifetime': '/app-views/lifetime',
}
if terminal_backend == 'vte'
  app_views_test_groups += {'terminal': '/app_views/terminal'}
endif
foreach group, path : app_views_test_groups
  test(
    'holder-gtk-app-views-' + group,
    app_views_test_exe,
    args: ['-p', path],
    env: app_views_test_env,
    suite: 'app-views',
    # GUI tests share display focus and the clipboard.
    is_parallel: false,
    # The window group alone takes up to 51 s on GitHub's Windows runners.
    timeout: 120,
    # Keep per-case timings in macOS CI output even when tests pass.
    verbose: host_machine.system() == 'darwin',
  )
endforeach

print_service_test_exe = executable(
  'holder-gtk-print-service-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/print_service.vala',
    'tests/print_service_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-print-service-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-print-service-tests', print_service_test_exe)

trash_tool_view_test_exe = executable(
  'holder-gtk-trash-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/trash.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/toolbox/trash_tool_view.vala',
    'tests/trash_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-trash-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-trash-tool-view-tests', trash_tool_view_test_exe)

resources_tool_view_test_exe = executable(
  'holder-gtk-resources-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/services/resources_service.vala',
    'src/controllers/resources.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/controllers/storage_location_draft.vala',
    'src/controllers/storage_locations.vala',
    'src/controllers/storage_location_presenter.vala',
    'src/controllers/google_drive_connect.vala',
    'src/controllers/resource_draft.vala',
    'src/controllers/resources_presenter.vala',
    'src/services/uri_launcher.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/adapters/windows_monospace.vala',
    'src/views/adapters/file_picker.vala',
    'src/views/toolbox/resources_tool_view.vala',
    'src/views/storage_settings.vala',
    'src/views/components/signal_scope.vala',
    'tests/support/storage_api_fakes.vala',
    'tests/storage_settings_test.vala',
    'tests/support/resources_view_support.vala',
    'tests/resources_tool_view_dialogs_test.vala',
    'tests/resources_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-resources-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-resources-tool-view-tests', resources_tool_view_test_exe)

milestones_tool_view_test_exe = executable(
  'holder-gtk-milestones-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/services/calendar_compat.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/controllers/milestones_presenter.vala',
    'src/controllers/milestone_draft.vala',
    'src/controllers/milestones.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/toolbox/milestones_tool_view.vala',
    'src/views/components/signal_scope.vala',
    'tests/milestones_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-milestones-tool-view-tests.p/internal.h',
  ] + calendar_compat_vala_args,
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-milestones-tool-view-tests', milestones_tool_view_test_exe)

scripts_tool_view_test_exe = executable(
  'holder-gtk-scripts-tool-view-tests',
  [
    'tests/support/gtk_warnings.vala',
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/utils/code_changes.vala',
    'src/controllers/markdown_editing.vala',
    'src/controllers/script_runs.vala',
    'src/views/components/running_line.vala',
    'src/views/components/markdown_highlighting.vala',
    'src/views/components/code_block_colours.vala',
    'src/views/adapters/windows_monospace.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/toolbox/scripts_tool_view.vala',
    'src/views/components/signal_scope.vala',
    'tests/scripts_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gtksourceview-5'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-scripts-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-scripts-tool-view-tests', scripts_tool_view_test_exe)

milestones_presenter_test_exe = executable(
  'holder-gtk-milestones-presenter-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/milestones_presenter.vala',
    'tests/milestones_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-milestones-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-milestones-presenter-tests', milestones_presenter_test_exe)

milestone_draft_test_exe = executable(
  'holder-gtk-milestone-draft-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/milestones_presenter.vala',
    'src/controllers/milestone_draft.vala',
    'tests/milestone_draft_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-milestone-draft-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-milestone-draft-tests', milestone_draft_test_exe)

milestones_controller_test_exe = executable(
  'holder-gtk-milestones-controller-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/milestones_presenter.vala',
    'src/controllers/milestone_draft.vala',
    'src/controllers/milestones.vala',
    'tests/milestones_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-milestones-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-milestones-controller-tests', milestones_controller_test_exe)

history_tool_view_test_exe = executable(
  'holder-gtk-history-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/controllers/history_lane_layout.vala',
    'src/controllers/history_presenter.vala',
    'src/controllers/project_history_presenter.vala',
    'src/controllers/history.vala',
    'src/views/adapters/text_clipboard.vala',
    'src/views/toolbox/history_tool_view.vala',
    holder_config,
    'tests/history_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-history-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-history-tool-view-tests', history_tool_view_test_exe)

history_lane_layout_test_exe = executable(
  'holder-gtk-history-lane-layout-tests',
  [
    'src/controllers/history_lane_layout.vala',
    'tests/history_lane_layout_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-history-lane-layout-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-history-lane-layout-tests', history_lane_layout_test_exe)

history_presenter_test_exe = executable(
  'holder-gtk-history-presenter-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/controllers/history_presenter.vala',
    'src/controllers/project_history_presenter.vala',
    'tests/history_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-history-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-history-presenter-tests', history_presenter_test_exe)

history_controller_test_exe = executable(
  'holder-gtk-history-controller-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/history_presenter.vala',
    'src/controllers/history.vala',
    'tests/history_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-history-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-history-controller-tests', history_controller_test_exe)

trash_controller_test_exe = executable(
  'holder-gtk-trash-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/trash.vala',
    'tests/trash_controller_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-trash-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-trash-controller-tests', trash_controller_test_exe)

recovery_controller_test_exe = executable(
  'holder-gtk-recovery-controller-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/ai_run_fakes.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/recovery_service.vala',
    'src/controllers/recovery.vala',
    'tests/recovery_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-recovery-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-recovery-controller-tests', recovery_controller_test_exe)

recovery_service_test_exe = executable(
  'holder-gtk-recovery-service-tests',
  [
    'src/services/recovery_service.vala',
    'tests/recovery_service_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-recovery-service-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-recovery-service-tests', recovery_service_test_exe)

parsers_health_test_exe = executable(
  'holder-gtk-parsers-health-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/health.vala',
    'tests/parsers_health_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-health-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-health-tests', parsers_health_test_exe)

parsers_trash_test_exe = executable(
  'holder-gtk-parsers-trash-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/trash.vala',
    'tests/parsers_trash_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-trash-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-trash-tests', parsers_trash_test_exe)

parsers_search_test_exe = executable(
  'holder-gtk-parsers-search-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/search.vala',
    'tests/parsers_search_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-search-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-search-tests', parsers_search_test_exe)

parsers_ai_test_exe = executable(
  'holder-gtk-parsers-ai-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/ai.vala',
    'tests/parsers_ai_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-ai-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-ai-tests', parsers_ai_test_exe)

parsers_cards_test_exe = executable(
  'holder-gtk-parsers-cards-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/cards.vala',
    'tests/parsers_cards_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-cards-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-cards-tests', parsers_cards_test_exe)

parsers_common_test_exe = executable(
  'holder-gtk-parsers-common-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'tests/parsers_common_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-common-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-common-tests', parsers_common_test_exe)

parsers_git_test_exe = executable(
  'holder-gtk-parsers-git-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/git.vala',
    'tests/parsers_git_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-git-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-git-tests', parsers_git_test_exe)

parsers_projects_test_exe = executable(
  'holder-gtk-parsers-projects-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/projects.vala',
    'tests/parsers_projects_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-projects-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-projects-tests', parsers_projects_test_exe)

parsers_resources_test_exe = executable(
  'holder-gtk-parsers-resources-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/services/parsers/common.vala',
    'src/services/parsers/resources.vala',
    'tests/parsers_resources_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-parsers-resources-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-parsers-resources-tests', parsers_resources_test_exe)

toolbox_breadcrumb_controller_test_exe = executable(
  'holder-gtk-toolbox-breadcrumb-controller-tests',
  [
    'src/controllers/toolbox_breadcrumb.vala',
    'tests/toolbox_breadcrumb_controller_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-toolbox-breadcrumb-controller-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-toolbox-breadcrumb-controller-tests', toolbox_breadcrumb_controller_test_exe)

toolbox_small_views_test_exe = executable(
  'holder-gtk-toolbox-small-views-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/state/activity_log.vala',
    'src/services/core_interfaces.vala',
    'src/views/search.vala',
    'src/views/components/navigation_breadcrumbs.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/adapters/windows_monospace.vala',
    'src/views/adapters/windows_text_size.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/controllers/debug_log.vala',
    'src/services/github_sharing.vala',
    'src/services/missing_projects.vala',
    'src/services/project_settings.vala',
    'src/services/http_transport.vala',
    'src/services/recovery_service.vala',
    'src/services/uri_launcher.vala',
    'src/controllers/github_sharing_text.vala',
    'src/controllers/shared_project_sync.vala',
    'src/controllers/recovery_dialog_ops.vala',
    'src/views/adapters/file_picker.vala',
    'src/views/adapters/text_clipboard.vala',
    'src/views/components/github_account_box.vala',
    holder_config,
    'tests/toolbox_small_views_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-toolbox-small-views-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-toolbox-small-views-tests', toolbox_small_views_test_exe)

flowboard_pane_test_exe = executable(
  'holder-gtk-flowboard-pane-tests',
  [
    holder_config,
    'src/utils/main_key.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/utils/text_utils.vala',
    'src/controllers/flowboard_presenter.vala',
    'src/controllers/flowboard.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/views/flowboard_pane.vala',
    'src/views/toolbox/flowboard_tool_view.vala',
    'tests/support/flowboard_view_support.vala',
    'tests/flowboard_pane_interaction_test.vala',
    'tests/flowboard_tool_view_test.vala',
    'tests/flowboard_pane_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-flowboard-pane-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-flowboard-pane-tests', flowboard_pane_test_exe)

sidebar_pane_test_exe = executable(
  'holder-gtk-sidebar-pane-tests',
  [
    holder_config,
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/ai.vala',
    'src/utils/text_utils.vala',
    'src/models/project_place.vala',
    'src/views/project_row.vala',
    'src/views/sidebar.vala',
    'tests/sidebar_pane_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-sidebar-pane-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

# The sidebar context-menu tests grab the shared display while a popover is open.
test('holder-gtk-sidebar-pane-tests', sidebar_pane_test_exe, is_parallel: false)

preferences_dialog_test_exe = executable(
  'holder-gtk-preferences-dialog-tests',
  [
    holder_config,
    'src/utils/main_key.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/services/editor_font_style.vala',
    'src/services/app_font.vala',
    'src/views/adapters/windows_text_size.vala',
    'src/views/components/font_choice.vala',
    'src/controllers/editor_spellcheck.vala',
    'src/views/adapters/font_picker.vala',
    'src/models/project.vala',
    'src/views/settings_dialog.vala',
    'src/views/project_override_row.vala',
    'src/views/preferences_dialog.vala',
    'tests/preferences_dialog_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('libadwaita-1'),
    dependency('libspelling-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-preferences-dialog-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-preferences-dialog-tests', preferences_dialog_test_exe)

languages_settings_test_exe = executable(
  'holder-gtk-languages-settings-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/views/project_override_row.vala',
    'src/views/languages_settings.vala',
    'tests/languages_settings_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-languages-settings-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-languages-settings-tests', languages_settings_test_exe)

scripts_settings_test_exe = executable(
  'holder-gtk-scripts-settings-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/views/components/signal_scope.vala',
    'src/views/scripts_settings.vala',
    'tests/scripts_settings_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-scripts-settings-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-scripts-settings-tests', scripts_settings_test_exe)

window_actions_test_exe = executable(
  'holder-gtk-window-actions-tests',
  [
    'src/utils/main_key.vala',
    holder_config,
    'src/services/app_settings.vala',
    'src/models/project.vala',
    'src/services/project_overrides.vala',
    'src/services/editor_font_style.vala',
    'src/services/app_font.vala',
    'src/views/adapters/windows_text_size.vala',
    'src/views/components/font_choice.vala',
    'src/controllers/editor_spellcheck.vala',
    'src/views/adapters/font_picker.vala',
    'src/views/settings_dialog.vala',
    'src/views/project_override_row.vala',
    'src/views/preferences_dialog.vala',
    'src/views/adapters/window_actions.vala',
    'tests/window_actions_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gtksourceview-5'),
    dependency('libadwaita-1'),
    dependency('libspelling-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-actions-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-actions-tests', window_actions_test_exe)

ai_catalog_panel_view_test_exe = executable(
  'holder-gtk-ai-catalog-panel-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/uri_launcher.vala',
    'src/controllers/ai_catalog.vala',
    'src/views/ai_panel/catalog.vala',
    'tests/ai_catalog_panel_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-catalog-panel-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-ai-catalog-panel-view-tests', ai_catalog_panel_view_test_exe)

assistant_settings_test_exe = executable(
  'holder-gtk-assistant-settings-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/gtk_warnings.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/uri_launcher.vala',
    'src/controllers/ai_config_presenter.vala',
    'src/controllers/ai_config_drafts.vala',
    'src/views/assistant_settings.vala',
    'src/views/project_override_row.vala',
    'src/views/ai_panel/narrow_layout.vala',
    'src/views/ai_panel/provider_plan.vala',
    'src/views/components/signal_scope.vala',
    'tests/assistant_settings_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-assistant-settings-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-assistant-settings-tests', assistant_settings_test_exe)

ai_panel_view_test_exe = executable(
  'holder-gtk-ai-panel-view-tests',
  [
    holder_config,
    'src/utils/main_key.vala',
    'tests/support/test_utils.vala',
    'tests/support/gtk_warnings.vala',
    'tests/support/dialog_frames.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/uri_launcher.vala',
    'src/controllers/ai_config_presenter.vala',
    'src/controllers/ai_config_drafts.vala',
    'src/views/assistant_settings.vala',
    'src/views/project_override_row.vala',
    'src/views/ai_panel/narrow_layout.vala',
    'src/views/ai_panel/provider_plan.vala',
    'src/views/components/signal_scope.vala',
    'src/views/components/markdown_highlighting.vala',
    'src/controllers/internal_link.vala',
    'src/controllers/markdown_links.vala',
    'src/views/ai_panel/conversation_view.vala',
    'src/models/ai_card_proposal.vala',
    'src/models/ai_connection_proposal.vala',
    'src/models/ai_change_plan.vala',
    'src/views/ai_panel.vala',
    'src/controllers/history_presenter.vala',
    'src/controllers/project_history_presenter.vala',
    'src/views/ai_panel/assignments.vala',
    'src/views/ai_panel/delegation.vala',
    'src/views/ai_panel/card_review.vala',
    'src/views/editor_text_merger.vala',
    'tests/ai_panel_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gtksourceview-5'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-ai-panel-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

ai_panel_view_test_env = environment()
ai_panel_view_test_env.set(
  'HOLDER_MARKDOWN_LANGUAGE_DIR',
  meson.project_source_root() / 'data' / 'gtksourceview-5' / 'language-specs',
)

test('holder-gtk-ai-panel-view-tests', ai_panel_view_test_exe, env: ai_panel_view_test_env)

tag_navigation_test_exe = executable(
  'holder-gtk-tag-navigation-tests',
  [
    'src/models/card.vala',
    'src/controllers/tag_navigation.vala',
    'tests/tag_navigation_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tag-navigation-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tag-navigation-tests', tag_navigation_test_exe)

tag_highlighting_test_exe = executable(
  'holder-gtk-tag-highlighting-tests',
  [
    'src/models/card.vala',
    'src/controllers/tag_highlighting.vala',
    'tests/tag_highlighting_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tag-highlighting-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tag-highlighting-tests', tag_highlighting_test_exe)

tags_tool_view_test_exe = executable(
  'holder-gtk-tags-tool-view-tests',
  [
    'tests/support/test_utils.vala',
    'tests/support/main_controller_fakes.vala',
    'src/services/editor_recovery_draft_service.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/tags_presenter.vala',
    'src/views/toolbox/tool_adapter.vala',
    'src/controllers/tool_scope_presenter.vala',
    'src/controllers/card_suggestions.vala',
    'src/views/toolbox/tags_tool_view.vala',
    'tests/tags_tool_view_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('libadwaita-1'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tags-tool-view-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tags-tool-view-tests', tags_tool_view_test_exe)

card_suggestions_test_exe = executable(
  'holder-gtk-card-suggestions-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/models/toolbox_nav.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/card_suggestions.vala',
    'tests/card_suggestions_test.vala',
  ],
  dependencies: [
    dependency('gtk4'),
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-card-suggestions-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-card-suggestions-tests', card_suggestions_test_exe)
endif

tags_presenter_test_exe = executable(
  'holder-gtk-tags-presenter-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/tags_presenter.vala',
    'tests/tags_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-tags-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-tags-presenter-tests', tags_presenter_test_exe)

asset_preview_presenter_test_exe = executable(
  'holder-gtk-asset-preview-presenter-tests',
  [
    'src/controllers/asset_preview_presenter.vala',
    'tests/asset_preview_presenter_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-asset-preview-presenter-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-asset-preview-presenter-tests', asset_preview_presenter_test_exe)

inline_image_decoration_plan_test_exe = executable(
  'holder-gtk-inline-image-decoration-plan-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/markdown_resource_images.vala',
    'src/controllers/inline_image_decoration_plan.vala',
    'tests/inline_image_decoration_plan_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-inline-image-decoration-plan-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-inline-image-decoration-plan-tests', inline_image_decoration_plan_test_exe)

connections_board_geometry_test_exe = executable(
  'holder-gtk-connections-board-geometry-tests',
  [
    'src/controllers/connections_board_geometry.vala',
    'tests/connections_board_geometry_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-board-geometry-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-board-geometry-tests', connections_board_geometry_test_exe)

connections_board_builder_test_exe = executable(
  'holder-gtk-connections-board-builder-tests',
  [
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/app_settings.vala',
    'src/services/project_overrides.vala',
    'src/controllers/connections.vala',
    'src/controllers/connections_board_presenter.vala',
    'src/controllers/connections_board_builder.vala',
    'tests/connections_board_builder_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libadwaita-1'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-connections-board-builder-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-connections-board-builder-tests', connections_board_builder_test_exe)

window_close_guard_test_exe = executable(
  'holder-gtk-window-close-guard-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/window_close_guard.vala',
    'tests/window_close_guard_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-close-guard-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-close-guard-tests', window_close_guard_test_exe)

asset_import_flow_test_exe = executable(
  'holder-gtk-asset-import-flow-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/http_transport.vala',
    'src/controllers/asset_preview.vala',
    'src/controllers/markdown_resource_images.vala',
    'src/controllers/asset_import_flow.vala',
    'tests/asset_import_flow_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
    dependency('libsoup-3.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-asset-import-flow-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-asset-import-flow-tests', asset_import_flow_test_exe)

attachment_selection_test_exe = executable(
  'holder-gtk-attachment-selection-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/controllers/asset_preview.vala',
    'src/controllers/attachment_selection.vala',
    'tests/attachment_selection_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-attachment-selection-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-attachment-selection-tests', attachment_selection_test_exe)

inline_image_refresh_test_exe = executable(
  'holder-gtk-inline-image-refresh-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/services/asset_cache.vala',
    'src/controllers/markdown_resource_images.vala',
    'src/controllers/inline_image_refresh.vala',
    'tests/inline_image_refresh_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-inline-image-refresh-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-inline-image-refresh-tests', inline_image_refresh_test_exe)

window_logic_test_exe = executable(
  'holder-gtk-window-logic-tests',
  [
    'tests/support/test_utils.vala',
    'src/models/server.vala',
    'src/models/project.vala',
    'src/models/card.vala',
    'src/models/flowboard.vala',
    'src/models/ai.vala',
    'src/models/git.vala',
    'src/models/recovery.vala',
    'src/models/card_context.vala',
    'src/models/activity_details.vala',
    'src/models/nudges.vala',
    'src/services/core_interfaces.vala',
    'src/state/app_state.vala',
    'src/controllers/effective_selection.vala',
    'src/controllers/window_presenter.vala',
    'tests/window_logic_test.vala',
  ],
  dependencies: [
    dependency('gio-2.0'),
    dependency('gee-0.8'),
    dependency('json-glib-1.0'),
  ],
  vala_args: [
    '--target-glib=2.70',
    '--internal-header=holder-gtk-window-logic-tests.p/internal.h',
  ],
  c_args: vala_generated_c_args,
  install: false,
)

test('holder-gtk-window-logic-tests', window_logic_test_exe)
