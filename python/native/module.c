#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <stdbool.h>

#include <holder/holder_api.h>

#include <string.h>

#ifndef PyCFunction_CAST
#define PyCFunction_CAST(function) ((PyCFunction)(void (*)(void))(function))
#endif

typedef struct {
    PyObject *holder_error;
} holder_module_state;

typedef struct {
    PyObject_HEAD
    holder_context *context;
} ContextObject;

static holder_module_state *
get_module_state_from_context(ContextObject *self)
{
    PyObject *module = PyType_GetModule(Py_TYPE(self));
    if (module == NULL) {
        return NULL;
    }
    return PyModule_GetState(module);
}

static int
raise_holder_error(ContextObject *self, int result, holder_error *error)
{
    const char *message = error != NULL ? holder_error_message(error) : "libholder operation failed";

    if (result == HOLDER_ERROR_ALLOCATION) {
        holder_error_destroy(error);
        PyErr_NoMemory();
        return -1;
    }

    PyObject *exception = PyExc_RuntimeError;
    if (result == HOLDER_ERROR_INVALID_ARGUMENT) {
        exception = PyExc_ValueError;
    } else {
        holder_module_state *state = get_module_state_from_context(self);
        if (state == NULL) {
            holder_error_destroy(error);
            return -1;
        }
        exception = state->holder_error;
    }

    PyObject *instance = PyObject_CallFunction(exception, "s", message);
    holder_error_destroy(error);
    if (instance != NULL) {
        PyObject *code = PyLong_FromLong(result);
        if (code != NULL && PyObject_SetAttrString(instance, "native_status", code) == 0) {
            PyErr_SetObject(exception, instance);
        }
        Py_XDECREF(code);
        Py_DECREF(instance);
    }
    return -1;
}

static int
ensure_context_open(ContextObject *self)
{
    if (self->context == NULL) {
        PyErr_SetString(PyExc_RuntimeError, "Holder context is closed");
        return 0;
    }
    return 1;
}

static int
put_text(PyObject *record, const char *name, const char *value)
{
    PyObject *text = value == NULL ? Py_NewRef(Py_None) : PyUnicode_FromString(value);
    if (text == NULL) return -1;
    const int result = PyDict_SetItemString(record, name, text);
    Py_DECREF(text);
    return result;
}

static int
put_int64(PyObject *record, const char *name, int64_t value)
{
    PyObject *number = PyLong_FromLongLong(value);
    if (number == NULL) return -1;
    const int result = PyDict_SetItemString(record, name, number);
    Py_DECREF(number);
    return result;
}

static int
put_optional_int64(PyObject *record, const char *name, const int64_t *value)
{
    if (value == NULL) return put_text(record, name, NULL);
    return put_int64(record, name, *value);
}

static int
put_double(PyObject *record, const char *name, double value)
{
    PyObject *number = PyFloat_FromDouble(value);
    if (number == NULL) return -1;
    const int result = PyDict_SetItemString(record, name, number);
    Py_DECREF(number);
    return result;
}

static PyObject *
card_record(const char *card_id, const char *project_id, const char *title,
            const char *rel_path, const char *parent_card_id, double sort_key,
            int64_t created_at, int64_t updated_at, const int64_t *deleted_at,
            const char *card_type, const char *content)
{
    PyObject *record = PyDict_New();
    if (record == NULL) return NULL;
    if (put_text(record, "card_id", card_id) < 0 ||
        put_text(record, "project_id", project_id) < 0 ||
        put_text(record, "title", title) < 0 ||
        put_text(record, "rel_path", rel_path) < 0 ||
        put_text(record, "parent_card_id", parent_card_id) < 0 ||
        put_double(record, "sort_key", sort_key) < 0 ||
        put_int64(record, "created_at", created_at) < 0 ||
        put_int64(record, "updated_at", updated_at) < 0 ||
        put_optional_int64(record, "deleted_at", deleted_at) < 0 ||
        put_text(record, "card_type", card_type) < 0 ||
        (content != NULL && put_text(record, "content", content) < 0)) {
        Py_DECREF(record);
        return NULL;
    }
    return record;
}

static int
put_string_list(PyObject *record, const char *name, holder_string_list values)
{
    PyObject *list = PyList_New(0);
    if (list == NULL) return -1;
    for (size_t i = 0; i < values.count; ++i) {
        PyObject *item = PyUnicode_FromString(values.items[i]);
        if (item == NULL || PyList_Append(list, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(list);
            return -1;
        }
        Py_DECREF(item);
    }
    const int result = PyDict_SetItemString(record, name, list);
    Py_DECREF(list);
    return result;
}

static int
put_prompt(PyObject *record, const holder_card_prompt *prompted)
{
    if (prompted == NULL) return put_text(record, "prompted", NULL);
    PyObject *prompt = PyDict_New();
    if (prompt == NULL) return -1;
    const int result = put_text(prompt, "prompt", prompted->prompt) < 0 ||
            put_text(prompt, "provider", prompted->provider) < 0 ||
            put_text(prompt, "model", prompted->model) < 0 ||
            put_text(prompt, "outcome", prompted->outcome) < 0 ||
            put_text(prompt, "failure", prompted->failure) < 0 ||
            put_text(prompt, "proposal", prompted->proposal) < 0 ||
            PyDict_SetItemString(record, "prompted", prompt) < 0 ? -1 : 0;
    Py_DECREF(prompt);
    return result;
}

static PyObject *
full_card_record(const holder_card *card)
{
    PyObject *record = card_record(card->card_id, card->project_id, card->title,
        card->rel_path, card->parent_card_id, card->sort_key, card->created_at,
        card->updated_at, card->deleted_at, card->card_type, card->content);
    if (record == NULL) return NULL;
    PyObject *occurrences = PyList_New(0);
    if (occurrences == NULL) {
        Py_DECREF(record);
        return NULL;
    }
    for (size_t i = 0; i < card->tag_occurrences.count; ++i) {
        const holder_tag_occurrence *occurrence = &card->tag_occurrences.items[i];
        PyObject *item = Py_BuildValue("{s:s,s:L,s:L}", "tag", occurrence->tag,
            "byte_start", (long long)occurrence->byte_start,
            "byte_end", (long long)occurrence->byte_end);
        if (item == NULL || PyList_Append(occurrences, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(occurrences);
            Py_DECREF(record);
            return NULL;
        }
        Py_DECREF(item);
    }
    const int result = PyDict_SetItemString(record, "tag_occurrences", occurrences);
    Py_DECREF(occurrences);
    if (result < 0 || put_text(record, "revision", card->revision) < 0 ||
        put_string_list(record, "tags", card->tags) < 0 ||
        put_string_list(record, "removable_tags", card->removable_tags) < 0 ||
        PyDict_SetItemString(record, "written_by_ai", card->written_by_ai ? Py_True : Py_False) < 0 ||
        put_prompt(record, card->prompted) < 0) {
        Py_DECREF(record);
        return NULL;
    }
    return record;
}

static PyObject *
reference_candidate_record(const holder_card_reference_candidate *candidate)
{
    PyObject *record = PyDict_New();
    if (record == NULL) return NULL;
    if (put_text(record, "card_id", candidate->card_id) < 0 ||
        put_text(record, "title", candidate->title) < 0 ||
        put_optional_int64(record, "deleted_at", candidate->deleted_at) < 0) {
        Py_DECREF(record);
        return NULL;
    }
    return record;
}

static PyObject *
project_record(const char *project_id, const char *name, const char *root_path,
               const char *git_remote_url, const char *git_provider,
               holder_project_privacy_mode privacy_mode, const char *project_key_id,
               int64_t created_at, int64_t updated_at,
               bool is_home, bool can_be_shared)
{
    PyObject *record = PyDict_New();
    if (record == NULL) return NULL;
    if (put_text(record, "project_id", project_id) < 0 ||
        put_text(record, "name", name) < 0 ||
        put_text(record, "root_path", root_path) < 0 ||
        put_text(record, "git_remote_url", git_remote_url) < 0 ||
        put_text(record, "git_provider", git_provider) < 0 ||
        put_text(record, "privacy_mode", privacy_mode == HOLDER_PROJECT_PRIVACY_MODE_PLAIN
                                      ? "plain" : "encrypted_git") < 0 ||
        put_text(record, "project_key_id", project_key_id) < 0 ||
        put_int64(record, "created_at", created_at) < 0 ||
        put_int64(record, "updated_at", updated_at) < 0 ||
        PyDict_SetItemString(record, "is_home", is_home ? Py_True : Py_False) < 0 ||
        PyDict_SetItemString(record, "can_be_shared", can_be_shared ? Py_True : Py_False) < 0) {
        Py_DECREF(record);
        return NULL;
    }
    return record;
}

static int
Context_init(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *data_dir = NULL;
    const char *schema_sql = NULL;
    static char *keywords[] = {"data_dir", "schema_sql", NULL};

    if (!PyArg_ParseTupleAndKeywords(
            args,
            kwargs,
            "ss:Context",
            keywords,
            &data_dir,
            &schema_sql)) {
        return -1;
    }

    holder_context *new_context = NULL;
    holder_error *error = NULL;
    const int result = holder_context_open(data_dir, schema_sql, &new_context, &error);
    if (result != HOLDER_OK) {
        return raise_holder_error(self, result, error);
    }
    holder_error_destroy(error);

    holder_context *old_context = self->context;
    self->context = new_context;
    holder_context_destroy(old_context);
    return 0;
}

static void
Context_dealloc(ContextObject *self)
{
    holder_context_destroy(self->context);
    self->context = NULL;
    Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *
Context_close(ContextObject *self, PyObject *Py_UNUSED(ignored))
{
    holder_context *context = self->context;
    self->context = NULL;
    holder_context_destroy(context);
    Py_RETURN_NONE;
}

static PyObject *
Context_enter(ContextObject *self, PyObject *Py_UNUSED(ignored))
{
    if (!ensure_context_open(self)) {
        return NULL;
    }
    return Py_NewRef(self);
}

static PyObject *
Context_exit(ContextObject *self, PyObject *Py_UNUSED(args))
{
    return Context_close(self, NULL);
}

static PyObject *
Context_create_project(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *name = NULL, *id_scheme = NULL;
    static char *keywords[] = {"name", "id_scheme", NULL};

    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s|$z:create_project", keywords,
                                    &name, &id_scheme)) {
        return NULL;
    }
    if (!ensure_context_open(self)) {
        return NULL;
    }

    holder_new_project request = {0};
    request.name = name;
    request.privacy_mode = HOLDER_NEW_PROJECT_PRIVACY_MODE_PLAIN;
    if (id_scheme != NULL) {
        if (strcmp(id_scheme, "uuid4") == 0) {
            request.id_scheme = HOLDER_NEW_PROJECT_ID_SCHEME_UUID4;
        } else if (strcmp(id_scheme, "uuid7") == 0) {
            request.id_scheme = HOLDER_NEW_PROJECT_ID_SCHEME_UUID7;
        } else {
            PyErr_SetString(PyExc_ValueError, "Unknown Holder project ID scheme");
            return NULL;
        }
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    holder_error *error = NULL;
    const holder_project *project = NULL;
    const int result = holder_create_project(self->context, &request, arena, &project, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = project_record(project->project_id, project->name, project->root_path,
        project->git_remote_url, project->git_provider, project->privacy_mode,
        project->project_key_id, project->created_at, project->updated_at,
        project->is_home, project->can_be_shared);
    holder_arena_free(arena);
    return record;
}

static PyObject *
restore_recovery(ContextObject *self, const holder_recovery_snapshot_restore *request,
                 const char *asset_directory)
{
    if (!ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    holder_error *error = NULL;
    const holder_project *project = NULL;
    const int result = asset_directory == NULL
        ? holder_restore_recovery_snapshot(self->context, request, arena, &project, &error)
        : holder_restore_recovery_bundle(
            self->context, request, asset_directory, arena, &project, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = project_record(project->project_id, project->name, project->root_path,
        project->git_remote_url, project->git_provider, project->privacy_mode,
        project->project_key_id, project->created_at, project->updated_at,
        project->is_home, project->can_be_shared);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_restore_recovery_snapshot(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    holder_recovery_snapshot_restore request = {
        .privacy_mode = HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN,
        .commit_message = "Restore project recovery snapshot",
    };
    static char *keywords[] = {"snapshot", "name", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:restore_recovery_snapshot", keywords,
                                    &request.snapshot, &request.project_name)) return NULL;
    return restore_recovery(self, &request, NULL);
}

static PyObject *
Context_restore_recovery_bundle(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    holder_recovery_snapshot_restore request = {
        .privacy_mode = HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN,
        .commit_message = "Restore project recovery bundle",
    };
    const char *asset_directory;
    static char *keywords[] = {"snapshot", "asset_directory", "name", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:restore_recovery_bundle", keywords,
                                    &request.snapshot, &asset_directory, &request.project_name)) {
        return NULL;
    }
    return restore_recovery(self, &request, asset_directory);
}

static PyObject *
Context_restore_recovery_snapshot_file(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *path = NULL;
    const char *name = NULL;
    const char *asset_directory = NULL;
    static char *keywords[] = {"path", "name", "asset_directory", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|z:restore_recovery_snapshot_file", keywords,
                                    &path, &name, &asset_directory) || !ensure_context_open(self)) {
        return NULL;
    }

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    holder_error *error = NULL;
    const holder_project *project = NULL;
    const int result = holder_restore_recovery_snapshot_file(
        self->context, path, name, asset_directory, arena, &project, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = project_record(project->project_id, project->name, project->root_path,
        project->git_remote_url, project->git_provider, project->privacy_mode,
        project->project_key_id, project->created_at, project->updated_at,
        project->is_home, project->can_be_shared);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_list_projects(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *name = NULL, *order = NULL;
    PyObject *after = Py_None, *before = Py_None;
    int limit = 0, offset = 0, include_card_counts = 0;
    static char *keywords[] = {"name", "updated_after", "updated_before", "order",
                               "limit", "offset", "include_card_counts", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|$zOOziip:list_projects", keywords,
                                    &name, &after, &before, &order, &limit, &offset,
                                    &include_card_counts) || !ensure_context_open(self)) {
        return NULL;
    }
    int64_t updated_after = 0, updated_before = 0;
    if (after != Py_None) {
        updated_after = PyLong_AsLongLong(after);
        if (PyErr_Occurred()) return NULL;
    }
    if (before != Py_None) {
        updated_before = PyLong_AsLongLong(before);
        if (PyErr_Occurred()) return NULL;
    }
    holder_list_projects_order selected_order = HOLDER_LIST_PROJECTS_ORDER_NONE;
    if (order != NULL) {
        static const struct {
            const char *name;
            holder_list_projects_order value;
        } orders[] = {
            {"updated_at_desc", HOLDER_LIST_PROJECTS_ORDER_UPDATED_AT_DESC},
            {"updated_at_asc", HOLDER_LIST_PROJECTS_ORDER_UPDATED_AT_ASC},
            {"created_at_desc", HOLDER_LIST_PROJECTS_ORDER_CREATED_AT_DESC},
            {"created_at_asc", HOLDER_LIST_PROJECTS_ORDER_CREATED_AT_ASC},
            {"name_desc", HOLDER_LIST_PROJECTS_ORDER_NAME_DESC},
            {"name_asc", HOLDER_LIST_PROJECTS_ORDER_NAME_ASC},
        };
        for (size_t i = 0; i < sizeof orders / sizeof *orders; ++i) {
            if (strcmp(order, orders[i].name) == 0) {
                selected_order = orders[i].value;
                break;
            }
        }
        if (selected_order == HOLDER_LIST_PROJECTS_ORDER_NONE) {
            PyErr_SetString(PyExc_ValueError, "Unknown Holder project order");
            return NULL;
        }
    }

    PyObject *records = PyList_New(0);
    if (records == NULL) return NULL;
    const int32_t page_size = limit;
    for (;;) {
        holder_arena *arena = holder_arena_new();
        if (arena == NULL) {
            Py_DECREF(records);
            return PyErr_NoMemory();
        }
        holder_error *error = NULL;
        const holder_project_list_item_list *page = NULL;
        const int result = holder_list_projects(self->context, name,
            after == Py_None ? NULL : &updated_after, before == Py_None ? NULL : &updated_before,
            selected_order, limit == 0 ? NULL : &page_size, offset, include_card_counts,
            arena, &page, &error);
        if (result != HOLDER_OK) {
            raise_holder_error(self, result, error);
            holder_arena_free(arena);
            Py_DECREF(records);
            return NULL;
        }
        holder_error_destroy(error);
        for (size_t i = 0; i < page->count; ++i) {
            const holder_project_list_item *project = &page->items[i];
            PyObject *record = project_record(project->project_id, project->name,
                project->root_path, project->git_remote_url, project->git_provider,
                project->privacy_mode, project->project_key_id, project->created_at,
                project->updated_at, project->is_home, project->can_be_shared);
            if (record == NULL ||
                (project->card_count != NULL && put_int64(record, "card_count", *project->card_count) < 0) ||
                (project->root_card_count != NULL && put_int64(record, "root_card_count", *project->root_card_count) < 0) ||
                PyList_Append(records, record) < 0) {
                Py_XDECREF(record);
                holder_arena_free(arena);
                Py_DECREF(records);
                return NULL;
            }
            Py_DECREF(record);
        }
        const size_t count = page->count;
        holder_arena_free(arena);
        if (limit != 0 || count < 100) return records;
        if (offset > INT32_MAX - 100) {
            Py_DECREF(records);
            PyErr_SetString(PyExc_OverflowError, "too many projects to list");
            return NULL;
        }
        offset += 100;
    }
}

static PyObject *
create_card(ContextObject *self, PyObject *args, PyObject *kwargs, int complete_record)
{
    const char *project_id = NULL;
    const char *title = NULL;
    const char *content = NULL;
    const char *parent_card_id = NULL;
    double sort_key = 0;
    long long created_timestamp = 0;
    long long updated_timestamp = 0;
    int written_by_ai_flag = 0;
    const char *card_type = NULL;
    static char *keywords[] = {
        "project_id", "title", "content", "parent_card_id", "sort_key", "created_at", "updated_at",
        "written_by_ai", "card_type", NULL
    };

    if (!PyArg_ParseTupleAndKeywords(
            args,
            kwargs,
            "ss|zz$dLLpz:create_card",
            keywords,
            &project_id,
            &title,
            &content,
            &parent_card_id,
            &sort_key,
            &created_timestamp,
            &updated_timestamp,
            &written_by_ai_flag,
            &card_type)) {
        return NULL;
    }
    if (!ensure_context_open(self)) {
        return NULL;
    }

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    holder_new_card request = {0};
    const bool written_by_ai = written_by_ai_flag != 0;
    request.written_by_ai = &written_by_ai;
    if (card_type != NULL && strcmp(card_type, "script") == 0) {
        request.card_type = HOLDER_NEW_CARD_CARD_TYPE_SCRIPT;
    } else if (card_type != NULL && strcmp(card_type, "plain") != 0) {
        holder_arena_free(arena);
        PyErr_SetString(PyExc_ValueError, "card_type must be 'plain' or 'script'");
        return NULL;
    }
    request.title = title;
    request.content = content;
    request.parent_card_id = parent_card_id;
    const int64_t created_at = created_timestamp;
    const int64_t updated_at = updated_timestamp;
    if (kwargs != NULL) {
        if (PyDict_GetItemString(kwargs, "sort_key") != NULL) request.sort_key = &sort_key;
        if (PyDict_GetItemString(kwargs, "created_at") != NULL) request.created_at = &created_at;
        if (PyDict_GetItemString(kwargs, "updated_at") != NULL) request.updated_at = &updated_at;
    }
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_create_card(self->context, project_id, &request,
        arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = complete_record ? full_card_record(card) :
        card_record(card->card_id, card->project_id, card->title, card->rel_path,
            card->parent_card_id, card->sort_key, card->created_at, card->updated_at,
            card->deleted_at, card->card_type, NULL);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_create_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return create_card(self, args, kwargs, 0);
}

static PyObject *
Context_create_card_record(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return create_card(self, args, kwargs, 1);
}

/* Milestone dates and records in the contract's shape: each date has a role and exactly one of a
 * day (YYYY-MM-DD) or an instant (RFC 3339). */
static PyObject *
milestone_dates(const holder_milestone_date_list *dates)
{
    PyObject *out = PyList_New(0);
    if (out == NULL) return NULL;
    for (size_t i = 0; i < dates->count; ++i) {
        const holder_milestone_date *value = &dates->items[i];
        PyObject *date = PyDict_New();
        if (date == NULL || put_text(date, "role", value->role) < 0 ||
            (value->date != NULL && put_text(date, "date", value->date) < 0) ||
            (value->datetime != NULL && put_text(date, "datetime", value->datetime) < 0) ||
            PyList_Append(out, date) < 0) {
            Py_XDECREF(date);
            Py_DECREF(out);
            return NULL;
        }
        Py_DECREF(date);
    }
    return out;
}

static PyObject *
milestone_people(const holder_milestone_person_list *people)
{
    PyObject *out = PyList_New(0);
    if (out == NULL) return NULL;
    for (size_t i = 0; i < people->count; ++i) {
        const holder_milestone_person *person = &people->items[i];
        const char *role;
        switch (person->role) {
            case HOLDER_MILESTONE_PERSON_ROLE_PARTICIPANT: role = "participant"; break;
            case HOLDER_MILESTONE_PERSON_ROLE_RESPONSIBLE: role = "responsible"; break;
            case HOLDER_MILESTONE_PERSON_ROLE_PROMISED_TO: role = "promised_to"; break;
            default:
                Py_DECREF(out);
                PyErr_SetString(PyExc_ValueError, "unknown milestone person role");
                return NULL;
        }
        PyObject *row = Py_BuildValue("{s:s,s:s}", "identity_id", person->identity_id, "role", role);
        if (row == NULL || PyList_Append(out, row) < 0) {
            Py_XDECREF(row);
            Py_DECREF(out);
            return NULL;
        }
        Py_DECREF(row);
    }
    return out;
}

static const struct {
    const char *name;
    holder_milestone_resolution_outcome outcome;
} milestone_outcomes[] = {
    {"outstanding", HOLDER_MILESTONE_RESOLUTION_OUTCOME_OUTSTANDING},
    {"completed", HOLDER_MILESTONE_RESOLUTION_OUTCOME_COMPLETED},
    {"cancelled", HOLDER_MILESTONE_RESOLUTION_OUTCOME_CANCELLED},
    {"skipped", HOLDER_MILESTONE_RESOLUTION_OUTCOME_SKIPPED},
    {NULL, 0},
};

static int
resolution_from_python(PyObject *value, holder_milestone_resolution *out)
{
    PyObject *outcome = PyDict_Check(value) ? PyDict_GetItemString(value, "outcome") : NULL;
    if (outcome == NULL || !PyUnicode_Check(outcome)) {
        PyErr_SetString(PyExc_TypeError, "resolution needs an outcome string");
        return 0;
    }
    for (size_t i = 0; milestone_outcomes[i].name != NULL; ++i) {
        if (PyUnicode_CompareWithASCIIString(outcome, milestone_outcomes[i].name) == 0) {
            out->outcome = milestone_outcomes[i].outcome;
            return 1;
        }
    }
    PyErr_SetString(PyExc_ValueError, "unknown milestone outcome");
    return 0;
}

static PyObject *
milestone_resolution(holder_milestone_resolution resolution)
{
    for (size_t i = 0; milestone_outcomes[i].name != NULL; ++i) {
        if (resolution.outcome == milestone_outcomes[i].outcome)
            return Py_BuildValue("{s:s}", "outcome", milestone_outcomes[i].name);
    }
    PyErr_SetString(PyExc_ValueError, "unknown milestone outcome");
    return NULL;
}

static PyObject *
milestone_record(const char *milestone_id, const char *project_id, const char *card_id,
                 const holder_milestone_date_list *dates, const holder_milestone_person_list *people,
                 holder_milestone_resolution resolution, const char *kind, const char *description,
                 int64_t created_at, int64_t updated_at, const char *card_title, int with_title)
{
    PyObject *record = PyDict_New();
    if (record == NULL) return NULL;
    PyObject *date_list = milestone_dates(dates);
    if (date_list == NULL || PyDict_SetItemString(record, "dates", date_list) < 0 ||
        put_text(record, "milestone_id", milestone_id) < 0 ||
        put_text(record, "project_id", project_id) < 0 ||
        put_text(record, "card_id", card_id) < 0 ||
        put_text(record, "kind", kind) < 0 ||
        put_text(record, "description", description) < 0 ||
        put_int64(record, "created_at", created_at) < 0 ||
        put_int64(record, "updated_at", updated_at) < 0 ||
        (with_title && put_text(record, "card_title", card_title) < 0)) {
        Py_XDECREF(date_list);
        Py_DECREF(record);
        return NULL;
    }
    Py_DECREF(date_list);
    PyObject *person_list = milestone_people(people);
    if (person_list == NULL || PyDict_SetItemString(record, "people", person_list) < 0) {
        Py_XDECREF(person_list);
        Py_DECREF(record);
        return NULL;
    }
    Py_DECREF(person_list);
    PyObject *resolved = milestone_resolution(resolution);
    if (resolved == NULL || PyDict_SetItemString(record, "resolution", resolved) < 0) {
        Py_XDECREF(resolved);
        Py_DECREF(record);
        return NULL;
    }
    Py_DECREF(resolved);
    return record;
}

static PyObject *
milestone_list_record(const holder_milestone_list *list)
{
    PyObject *out = PyList_New(0);
    if (out == NULL) return NULL;
    for (size_t i = 0; i < list->count; ++i) {
        const holder_milestone *m = &list->items[i];
        PyObject *record = milestone_record(m->milestone_id, m->project_id, m->card_id, &m->dates, &m->people,
                                            m->resolution, m->kind, m->description, m->created_at, m->updated_at, NULL, 0);
        if (record == NULL || PyList_Append(out, record) < 0) {
            Py_XDECREF(record);
            Py_DECREF(out);
            return NULL;
        }
        Py_DECREF(record);
    }
    return out;
}

/* Keep the caller's list or tuple alive while Core borrows its identity strings. */
static int
people_from_python(PyObject *value, holder_milestone_person_list *out)
{
    if (!PyList_Check(value) && !PyTuple_Check(value)) {
        PyErr_SetString(PyExc_TypeError, "people must be a list or tuple of dicts");
        return 0;
    }
    const Py_ssize_t count = PySequence_Fast_GET_SIZE(value);
    holder_milestone_person *items = count == 0 ? NULL : PyMem_Calloc((size_t)count, sizeof *items);
    if (count && items == NULL) {
        PyErr_NoMemory();
        return 0;
    }
    for (Py_ssize_t i = 0; i < count; ++i) {
        PyObject *row = PySequence_Fast_GET_ITEM(value, i);
        PyObject *identity = PyDict_Check(row) ? PyDict_GetItemString(row, "identity_id") : NULL;
        PyObject *role = PyDict_Check(row) ? PyDict_GetItemString(row, "role") : NULL;
        if (identity == NULL || role == NULL || !PyUnicode_Check(identity) || !PyUnicode_Check(role)) {
            PyErr_SetString(PyExc_TypeError, "each person needs an identity_id and role as strings");
            goto fail;
        }
        Py_ssize_t length;
        items[i].identity_id = PyUnicode_AsUTF8AndSize(identity, &length);
        if (!items[i].identity_id) goto fail;
        if (memchr(items[i].identity_id, 0, (size_t)length)) {
            PyErr_SetString(PyExc_ValueError, "identity_id contains a null character");
            goto fail;
        }
        if (PyUnicode_CompareWithASCIIString(role, "participant") == 0)
            items[i].role = HOLDER_MILESTONE_PERSON_ROLE_PARTICIPANT;
        else if (PyUnicode_CompareWithASCIIString(role, "responsible") == 0)
            items[i].role = HOLDER_MILESTONE_PERSON_ROLE_RESPONSIBLE;
        else if (PyUnicode_CompareWithASCIIString(role, "promised_to") == 0)
            items[i].role = HOLDER_MILESTONE_PERSON_ROLE_PROMISED_TO;
        else {
            PyErr_SetString(PyExc_ValueError, "unknown milestone person role");
            goto fail;
        }
    }
    out->items = items;
    out->count = (size_t)count;
    return 1;
fail:
    PyMem_Free(items);
    return 0;
}

/* The dates a caller passes: a sequence of dicts with "role" and "date" or "datetime". The strings
 * are borrowed from those dicts, which the caller keeps alive for the call. */
static int
dates_from_python(PyObject *value, holder_milestone_date **out_items, size_t *out_count)
{
    PyObject *sequence = PySequence_Fast(value, "dates must be a sequence of dicts");
    if (sequence == NULL) return 0;
    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    holder_milestone_date *items = count == 0 ? NULL : PyMem_Calloc((size_t)count, sizeof *items);
    if (count != 0 && items == NULL) {
        Py_DECREF(sequence);
        PyErr_NoMemory();
        return 0;
    }
    for (Py_ssize_t i = 0; i < count; ++i) {
        PyObject *date = PySequence_Fast_GET_ITEM(sequence, i);
        const char *names[] = {"role", "date", "datetime"};
        const char **fields[] = {&items[i].role, &items[i].date, &items[i].datetime};
        if (!PyDict_Check(date)) {
            PyErr_SetString(PyExc_TypeError, "each date must be a dict");
            goto fail;
        }
        for (int f = 0; f < 3; ++f) {
            /* Borrowed: the dict keeps the string alive for the call. */
            PyObject *field = PyDict_GetItemString(date, names[f]);
            if (field == NULL) {
                if (f == 0) {
                    PyErr_SetString(PyExc_KeyError, "role");
                    goto fail;
                }
                continue;
            }
            if (field == Py_None && f != 0) continue;
            *fields[f] = PyUnicode_AsUTF8(field);
            if (*fields[f] == NULL) goto fail;
        }
    }
    Py_DECREF(sequence);
    *out_items = items;
    *out_count = (size_t)count;
    return 1;
fail:
    PyMem_Free(items);
    Py_DECREF(sequence);
    return 0;
}

/* A partial update's text field: absent keeps it, None clears it, a string sets it. */
static int
change_from_python(PyObject *changes, const char *name, holder_string_change *out)
{
    PyObject *value = PyDict_GetItemString(changes, name);  /* Borrowed. */
    if (value == NULL) {
        out->change = HOLDER_KEEP;
        return 1;
    }
    if (value == Py_None) {
        out->change = HOLDER_CLEAR;
        return 1;
    }
    out->change = HOLDER_SET;
    out->value = PyUnicode_AsUTF8(value);
    return out->value != NULL;
}

static PyObject *
link_record(const holder_link *link)
{
    static const char *source_types[] = {"", "card", "ai_message"};
    static const char *target_types[] = {"", "card", "ai_message", "ai_thread", "resource", "identity"};
    const unsigned source = (unsigned)link->source_type;
    const unsigned target = (unsigned)link->target_type;
    PyObject *record = PyDict_New();
    if (record == NULL ||
        put_text(record, "source_project_id", link->source_project_id) < 0 ||
        put_text(record, "source_type", source < 3 ? source_types[source] : NULL) < 0 ||
        put_text(record, "source_id", link->source_id) < 0 ||
        put_text(record, "target_project_id", link->target_project_id) < 0 ||
        put_text(record, "target_type", target < sizeof target_types / sizeof target_types[0] ? target_types[target] : NULL) < 0 ||
        put_text(record, "target_id", link->target_id) < 0 ||
        put_text(record, "kind", link->kind) < 0 ||
        put_text(record, "label", link->label) < 0 ||
        put_int64(record, "created_at", link->created_at) < 0) {
        Py_XDECREF(record);
        return NULL;
    }
    return record;
}

static PyObject *
link_list_record(const holder_link_list *list)
{
    PyObject *out = PyList_New(0);
    if (out == NULL) return NULL;
    for (size_t i = 0; i < list->count; ++i) {
        PyObject *record = link_record(&list->items[i]);
        if (record == NULL || PyList_Append(out, record) < 0) {
            Py_XDECREF(record);
            Py_DECREF(out);
            return NULL;
        }
        Py_DECREF(record);
    }
    return out;
}

static PyObject *
Context_list_link_kinds(ContextObject *self, PyObject *Py_UNUSED(ignored))
{
    if (!ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_link_kind_labels_list *kinds = NULL;
    holder_error *error = NULL;
    const int result = holder_list_link_kinds(self->context, arena, &kinds, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);

    PyObject *records = PyList_New(0);
    if (records != NULL) for (size_t i = 0; i < kinds->count; ++i) {
        const holder_link_kind_labels *kind = &kinds->items[i];
        PyObject *record = Py_BuildValue("{s:s,s:s,s:s}", "kind", kind->kind,
            "forward_label", kind->forward_label, "reverse_label", kind->reverse_label);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(records);
            break;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_list_links(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    int include_deleted = 0;
    static char *keywords[] = {"project_id", "card_id", "include_deleted", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$p:list_links", keywords,
                                    &project_id, &card_id, &include_deleted) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_link_list *links = NULL;
    holder_error *error = NULL;
    const int result = holder_list_card_links(self->context, project_id, card_id,
        include_deleted != 0, arena, &links, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *out = link_list_record(links);
    holder_arena_free(arena);
    return out;
}

static PyObject *
Context_list_card_backlinks(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id;
    const char *scope = "local";
    int include_deleted = 0;
    static char *keywords[] = {"project_id", "card_id", "scope", "include_deleted", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$sp:list_card_backlinks", keywords,
                                    &project_id, &card_id, &scope, &include_deleted) ||
        !ensure_context_open(self)) return NULL;

    holder_list_card_backlinks_scope selection;
    if (strcmp(scope, "local") == 0) {
        selection = HOLDER_LIST_CARD_BACKLINKS_SCOPE_LOCAL;
    } else if (strcmp(scope, "external") == 0) {
        selection = HOLDER_LIST_CARD_BACKLINKS_SCOPE_EXTERNAL;
    } else if (strcmp(scope, "all_available") == 0) {
        selection = HOLDER_LIST_CARD_BACKLINKS_SCOPE_ALL_AVAILABLE;
    } else {
        PyErr_SetString(PyExc_ValueError, "scope must be 'local', 'external', or 'all_available'");
        return NULL;
    }

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_link_list *links = NULL;
    holder_error *error = NULL;
    const int result = holder_list_card_backlinks(self->context, project_id, card_id,
        selection, include_deleted != 0, arena, &links, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = link_list_record(links);
    holder_arena_free(arena);
    return records;
}

static PyObject *
resolve_card_reference(ContextObject *self, const holder_card_reference_resolve_request *request,
                       bool omit_absent)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_reference_resolve_data *resolved = NULL;
    holder_error *error = NULL;
    const int result = holder_resolve_card_reference(self->context, request,
        arena, &resolved, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    const char *status = resolved->status == HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_RESOLVED
        ? "resolved" : resolved->status == HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_AMBIGUOUS
        ? "ambiguous" : "not_found";
    PyObject *record = PyDict_New();
    if (record == NULL || put_text(record, "status", status) < 0 ||
        ((!omit_absent || resolved->match_kind != NULL) &&
         put_text(record, "match_kind", resolved->match_kind) < 0)) {
        Py_XDECREF(record);
        holder_arena_free(arena);
        return NULL;
    }
    if (resolved->card != NULL) {
        PyObject *card = reference_candidate_record(resolved->card);
        if (card == NULL || PyDict_SetItemString(record, "card", card) < 0) {
            Py_XDECREF(card);
            Py_DECREF(record);
            holder_arena_free(arena);
            return NULL;
        }
        Py_DECREF(card);
    }
    if (resolved->candidates != NULL) {
        PyObject *candidates = PyList_New(0);
        if (candidates == NULL) {
            Py_DECREF(record);
            holder_arena_free(arena);
            return NULL;
        }
        for (size_t i = 0; i < resolved->candidates->count; ++i) {
            PyObject *candidate = reference_candidate_record(&resolved->candidates->items[i]);
            if (candidate == NULL || PyList_Append(candidates, candidate) < 0) {
                Py_XDECREF(candidate);
                Py_DECREF(candidates);
                Py_DECREF(record);
                holder_arena_free(arena);
                return NULL;
            }
            Py_DECREF(candidate);
        }
        if (PyDict_SetItemString(record, "candidates", candidates) < 0) {
            Py_DECREF(candidates);
            Py_DECREF(record);
            holder_arena_free(arena);
            return NULL;
        }
        Py_DECREF(candidates);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_resolve_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:resolve_card", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_card_reference_resolve_request request = {0};
    request.project_id = project_id;
    request.reference = card_id;
    request.scope = HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_EITHER;
    return resolve_card_reference(self, &request, false);
}

static PyObject *
Context_resolve_card_reference(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *scope;
    holder_card_reference_resolve_request request = {0};
    static char *keywords[] = {"project_id", "reference", "scope", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:resolve_card_reference", keywords,
                                    &request.project_id, &request.reference, &scope) ||
        !ensure_context_open(self)) return NULL;
    if (strcmp(scope, "live") == 0) {
        request.scope = HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_LIVE;
    } else if (strcmp(scope, "trashed") == 0) {
        request.scope = HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_TRASHED;
    } else if (strcmp(scope, "either") == 0) {
        request.scope = HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_EITHER;
    } else {
        PyErr_SetString(PyExc_ValueError, "scope must be 'live', 'trashed', or 'either'");
        return NULL;
    }
    return resolve_card_reference(self, &request, true);
}

static PyObject *
get_card_metadata(ContextObject *self, PyObject *args, PyObject *kwargs, bool include_trash)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:get_card", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_metadata *card = NULL;
    holder_error *error = NULL;
    const int result = include_trash
        ? holder_get_card_any_state(self->context, project_id, card_id, arena, &card, &error)
        : holder_get_card_metadata(self->context, project_id, card_id, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = card_record(card->card_id, card->project_id, card->title,
        card->rel_path, card->parent_card_id, card->sort_key, card->created_at,
        card->updated_at, card->deleted_at, card->card_type, NULL);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_get_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return get_card_metadata(self, args, kwargs, true);
}

static PyObject *
Context_get_card_metadata(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return get_card_metadata(self, args, kwargs, false);
}

static PyObject *
Context_search_cards(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *query;
    int limit = 20;
    int offset = 0;
    static char *keywords[] = {"project_id", "q", "limit", "offset", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$ii:search_cards", keywords,
                                    &project_id, &query, &limit, &offset) ||
        !ensure_context_open(self)) return NULL;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const int32_t page_limit = limit;
    const holder_search_card_list *items = NULL;
    holder_error *error = NULL;
    const int result = holder_search_cards(self->context, project_id, query, &page_limit,
        offset, arena, &items, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);

    PyObject *records = PyList_New(0);
    if (records != NULL) for (size_t i = 0; i < items->count; ++i) {
        const holder_search_card *item = &items->items[i];
        PyObject *record = Py_BuildValue("{s:s,s:s,s:L,s:L,s:s,s:d,s:z}",
            "card_id", item->card_id, "title", item->title,
            "updated_at", (long long)item->updated_at, "created_at", (long long)item->created_at,
            "snippet", item->snippet, "rank", item->rank, "card_type", item->card_type);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(records);
            break;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_search_resources(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *query;
    int limit = 20;
    int offset = 0;
    static char *keywords[] = {"project_id", "q", "limit", "offset", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$ii:search_resources", keywords,
                                    &project_id, &query, &limit, &offset) ||
        !ensure_context_open(self)) return NULL;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const int32_t page_limit = limit;
    const holder_search_resource_list *items = NULL;
    holder_error *error = NULL;
    const int result = holder_search_resources(self->context, project_id, query, &page_limit,
        offset, arena, &items, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);

    PyObject *records = PyList_New(0);
    if (records != NULL) for (size_t i = 0; i < items->count; ++i) {
        const holder_search_resource *item = &items->items[i];
        PyObject *record = Py_BuildValue("{s:s,s:s,s:s,s:d}",
            "resource_id", item->resource_id, "label", item->label,
            "snippet", item->snippet, "rank", item->rank);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(records);
            break;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
search_text_ranges(const holder_search_text_range_list *ranges)
{
    PyObject *records = PyList_New(0);
    if (records == NULL) return NULL;
    for (size_t index = 0; index < ranges->count; ++index) {
        const holder_search_text_range *range = &ranges->items[index];
        PyObject *entry = Py_BuildValue("{s:i,s:i}", "start_byte", (int)range->start_byte,
            "end_byte", (int)range->end_byte);
        if (entry == NULL || PyList_Append(records, entry) < 0) {
            Py_XDECREF(entry);
            Py_DECREF(records);
            return NULL;
        }
        Py_DECREF(entry);
    }
    return records;
}

static PyObject *
Context_search_pdf_pages(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *query;
    int limit = 20;
    int offset = 0;
    static char *keywords[] = {"project_id", "q", "limit", "offset", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$ii:search_pdf_pages", keywords,
                                    &project_id, &query, &limit, &offset) ||
        !ensure_context_open(self)) return NULL;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const int32_t page_limit = limit;
    const holder_search_pdf_match_list *items = NULL;
    holder_error *error = NULL;
    const int result = holder_search_pdf_pages(self->context, project_id, query, &page_limit,
        offset, arena, &items, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);

    PyObject *records = PyList_New(0);
    if (records != NULL) for (size_t i = 0; i < items->count; ++i) {
        const holder_search_pdf_match *item = &items->items[i];
        const holder_search_pdf_page *page = &item->pdf_page;
        PyObject *snippet_ranges = search_text_ranges(&item->snippet_ranges);
        PyObject *page_ranges = snippet_ranges == NULL ? NULL : search_text_ranges(&item->page_match_ranges);
        PyObject *record = page_ranges == NULL ? NULL :
            Py_BuildValue("{s:s,s:s,s:s,s:d,s:{s:s,s:s,s:i},s:s,s:s,s:z,s:z,s:O,s:O}",
            "resource_id", item->resource_id, "label", item->label,
            "snippet", item->snippet, "rank", item->rank,
            "pdf_page", "asset_id", page->asset_id, "filename", page->filename,
            "page_number", (int)page->page_number, "extraction_id", item->extraction_id,
            "page_text_sha256", item->page_text_sha256,
            "translation_id", item->translation_id, "attachment_sha256", item->attachment_sha256,
            "snippet_ranges", snippet_ranges, "page_match_ranges", page_ranges);
        Py_XDECREF(snippet_ranges);
        Py_XDECREF(page_ranges);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(records);
            break;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_get_card_breadcrumbs(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:get_card_breadcrumbs", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_breadcrumb_list *breadcrumbs = NULL;
    holder_error *error = NULL;
    const int result = holder_get_card_breadcrumbs(self->context, project_id, card_id,
        arena, &breadcrumbs, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);

    PyObject *records = PyList_New(0);
    if (records != NULL) for (size_t i = 0; i < breadcrumbs->count; ++i) {
        const holder_card_breadcrumb *step = &breadcrumbs->items[i];
        const char *kind = step->kind == HOLDER_CARD_BREADCRUMB_KIND_PROJECT ? "project" : "card";
        PyObject *record = Py_BuildValue("{s:s,s:s,s:s}",
            "kind", kind, "id", step->id, "title", step->title);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(records);
            break;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
finish_project_record(ContextObject *self, int result, const holder_project *project,
                      holder_error *error, holder_arena *arena)
{
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = project_record(project->project_id, project->name, project->root_path,
            project->git_remote_url, project->git_provider, project->privacy_mode,
            project->project_key_id, project->created_at, project->updated_at,
        project->is_home, project->can_be_shared);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_get_project(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    static char *keywords[] = {"project_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:get_project", keywords,
                                    &project_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_project *project = NULL;
    holder_error *error = NULL;
    const int result = holder_get_project(self->context, project_id, arena, &project, &error);
    return finish_project_record(self, result, project, error, arena);
}

static PyObject *
Context_update_project(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *remote_url = NULL, *provider = NULL;
    holder_project_update request = {0};
    static char *keywords[] = {"project_id", "name", "git_remote_url", "git_provider", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s|$szz:update_project", keywords,
                                    &project_id, &request.name, &remote_url, &provider) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "git_remote_url") != NULL) {
        request.git_remote_url.change = remote_url == NULL ? HOLDER_CLEAR : HOLDER_SET;
        request.git_remote_url.value = remote_url;
    }
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "git_provider") != NULL) {
        request.git_provider.change = provider == NULL ? HOLDER_CLEAR : HOLDER_SET;
        request.git_provider.value = provider;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_project *project = NULL;
    holder_error *error = NULL;
    const int result = holder_update_project(self->context, project_id, &request, arena,
                                             &project, &error);
    return finish_project_record(self, result, project, error, arena);
}

static PyObject *
placement_record(const holder_asset_placement *placement)
{
    const char *encoding;
    switch (placement->encoding) {
    case HOLDER_ASSET_PLACEMENT_ENCODING_PLAIN:
        encoding = "plain";
        break;
    case HOLDER_ASSET_PLACEMENT_ENCODING_HOLDER_ASSET_V1:
        encoding = "holder_asset_v1";
        break;
    default:
        PyErr_SetString(PyExc_ValueError, "Unknown Holder asset placement encoding");
        return NULL;
    }
    return Py_BuildValue("{s:s,s:s,s:s,s:L,s:L}", "placement_id", placement->placement_id,
        "location_id", placement->location_id, "encoding", encoding,
        "stored_byte_size", (long long)placement->stored_byte_size,
        "created_at", (long long)placement->created_at);
}

/* Append a newly created record and release its local reference. */
static int
append_record(PyObject *list, PyObject *record)
{
    if (record == NULL) return -1;
    int result = PyList_Append(list, record);
    Py_DECREF(record);
    return result;
}

static PyObject *
asset_record(const holder_resource_asset *asset)
{
    PyObject *placements = PyList_New(0);
    if (placements == NULL) return NULL;
    for (size_t i = 0; i < asset->placements.count; ++i) {
        if (append_record(placements, placement_record(&asset->placements.items[i])) < 0) {
            Py_DECREF(placements);
            return NULL;
        }
    }
    PyObject *record = Py_BuildValue("{s:s,s:s,s:s,s:L,s:s,s:O,s:L,s:L}",
        "asset_id", asset->asset_id, "original_filename", asset->original_filename,
        "media_type", asset->media_type, "byte_size", (long long)asset->byte_size,
        "plaintext_sha256", asset->plaintext_sha256, "placements", placements,
        "created_at", (long long)asset->created_at, "updated_at", (long long)asset->updated_at);
    Py_DECREF(placements);
    return record;
}

static PyObject *
resource_metadata_record(holder_resource_metadata values)
{
    PyObject *metadata = PyDict_New();
    if (metadata == NULL) return NULL;
    for (size_t i = 0; i < values.count; ++i) {
        const holder_resource_metadata_entry *entry = &values.items[i];
        if (put_string_list(metadata, entry->key, entry->values) < 0) {
            Py_DECREF(metadata);
            return NULL;
        }
    }
    return metadata;
}

static PyObject *
resource_record(const holder_resource *resource)
{
    PyObject *metadata = resource_metadata_record(resource->metadata);
    if (metadata == NULL) return NULL;
    PyObject *assets = PyList_New(0);
    PyObject *record = NULL;
    if (assets == NULL) goto finish;

    for (size_t i = 0; i < resource->assets.count; ++i) {
        if (append_record(assets, asset_record(&resource->assets.items[i])) < 0) goto finish;
    }
    record = Py_BuildValue("{s:s,s:s,s:s,s:s,s:O,s:O,s:L,s:L}",
        "resource_id", resource->resource_id, "project_id", resource->project_id,
        "type", resource->type, "label", resource->label, "metadata", metadata, "assets", assets,
        "created_at", (long long)resource->created_at, "updated_at", (long long)resource->updated_at);

finish:
    Py_DECREF(metadata);
    Py_XDECREF(assets);
    return record;
}

static PyObject *
resource_list_record(const holder_resource_list *resources)
{
    PyObject *records = PyList_New(0);
    if (records == NULL) return NULL;
    for (size_t i = 0; i < resources->count; ++i) {
        if (append_record(records, resource_record(&resources->items[i])) < 0) {
            Py_DECREF(records);
            return NULL;
        }
    }
    return records;
}

static PyObject *
finish_resource_record(ContextObject *self, int result, const holder_resource *resource,
                       holder_error *error, holder_arena *arena)
{
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = resource_record(resource);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static void
free_resource_metadata(holder_resource_metadata metadata)
{
    for (size_t i = 0; i < metadata.count; ++i) {
        PyMem_Free((void *)metadata.items[i].values.items);
    }
    PyMem_Free((void *)metadata.items);
}

static const char *
resource_metadata_text(PyObject *value)
{
    Py_ssize_t length;
    const char *text = PyUnicode_AsUTF8AndSize(value, &length);
    if (text != NULL && memchr(text, '\0', (size_t)length) != NULL) {
        PyErr_SetString(PyExc_ValueError, "resource metadata cannot contain NUL characters");
        return NULL;
    }
    return text;
}

/* Borrow the strings from the request dict and lists for the duration of the native call. */
static bool
resource_metadata_from_python(PyObject *dict, holder_resource_metadata *out)
{
    if (dict == NULL) return true;
    const size_t count = (size_t)PyDict_Size(dict);
    if (count == 0) return true;
    holder_resource_metadata_entry *items = PyMem_Calloc(count, sizeof *items);
    if (items == NULL) {
        PyErr_NoMemory();
        return false;
    }
    const holder_resource_metadata data = {items, count};
    Py_ssize_t position = 0;
    size_t index = 0;
    PyObject *key, *value;
    while (PyDict_Next(dict, &position, &key, &value)) {
        holder_resource_metadata_entry *entry = &items[index++];
        entry->key = resource_metadata_text(key);
        if (entry->key == NULL) goto fail;
        if (!PyList_Check(value)) {
            PyErr_SetString(PyExc_TypeError, "resource metadata values must be lists of strings");
            goto fail;
        }
        const Py_ssize_t length = PyList_GET_SIZE(value);
        if (length == 0) continue;
        const char **strings = PyMem_Calloc((size_t)length, sizeof *strings);
        if (strings == NULL) {
            PyErr_NoMemory();
            goto fail;
        }
        entry->values.items = strings;
        entry->values.count = (size_t)length;
        for (Py_ssize_t i = 0; i < length; ++i) {
            strings[i] = resource_metadata_text(PyList_GET_ITEM(value, i));
            if (strings[i] == NULL) goto fail;
        }
    }
    *out = data;
    return true;

fail:
    free_resource_metadata(data);
    return false;
}

static PyObject *
get_or_delete_resource(ContextObject *self, PyObject *args, PyObject *kwargs, bool remove)
{
    const char *project_id;
    const char *resource_id;
    static char *keywords[] = {"project_id", "resource_id", NULL};
    const char *format = remove ? "ss:delete_resource" : "ss:get_resource";
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, format, keywords,
                                    &project_id, &resource_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_resource *resource = NULL;
    holder_error *error = NULL;
    const int result = remove
        ? holder_delete_resource(self->context, project_id, resource_id, arena, &resource, &error)
        : holder_get_resource(self->context, project_id, resource_id, arena, &resource, &error);
    return finish_resource_record(self, result, resource, error, arena);
}

static PyObject *
Context_get_resource(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return get_or_delete_resource(self, args, kwargs, false);
}

static PyObject *
Context_delete_resource(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return get_or_delete_resource(self, args, kwargs, true);
}

static PyObject *
Context_list_resource_backlinks(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *resource_id;
    int include_deleted = 0;
    static char *keywords[] = {"project_id", "resource_id", "include_deleted", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$p:list_resource_backlinks", keywords,
                                    &project_id, &resource_id, &include_deleted) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_link_list *links = NULL;
    holder_error *error = NULL;
    const int result = holder_list_resource_backlinks(self->context, project_id, resource_id,
                                                      include_deleted != 0, arena, &links, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = link_list_record(links);
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_create_resource(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    holder_new_resource request = {0};
    PyObject *metadata = NULL;
    long long create_time = 0, update_time = 0;
    static char *keywords[] = {
        "project_id", "type", "label", "resource_id", "metadata", "created_at", "updated_at", NULL
    };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss|$sO!LL:create_resource", keywords,
            &project_id, &request.type, &request.label, &request.resource_id,
            &PyDict_Type, &metadata, &create_time, &update_time) || !ensure_context_open(self)) {
        return NULL;
    }
    const int64_t created_at = create_time, updated_at = update_time;
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "created_at") != NULL) {
        request.created_at = &created_at;
    }
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "updated_at") != NULL) {
        request.updated_at = &updated_at;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    holder_resource_metadata data = {0};
    if (!resource_metadata_from_python(metadata, &data)) {
        holder_arena_free(arena);
        return NULL;
    }
    if (metadata != NULL) request.metadata = &data;
    const holder_resource *resource = NULL;
    holder_error *error = NULL;
    const int result = holder_create_resource(self->context, project_id, &request, arena,
                                               &resource, &error);
    free_resource_metadata(data);
    return finish_resource_record(self, result, resource, error, arena);
}

static PyObject *
Context_update_resource(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *resource_id;
    holder_resource_update request = {0};
    PyObject *metadata = NULL;
    long long update_time = 0;
    static char *keywords[] = {
        "project_id", "resource_id", "type", "label", "metadata", "updated_at", NULL
    };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$ssO!L:update_resource", keywords,
            &project_id, &resource_id, &request.type, &request.label, &PyDict_Type, &metadata,
            &update_time) || !ensure_context_open(self)) {
        return NULL;
    }
    const int64_t updated_at = update_time;
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "updated_at") != NULL) {
        request.updated_at = &updated_at;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    holder_resource_metadata data = {0};
    if (!resource_metadata_from_python(metadata, &data)) {
        holder_arena_free(arena);
        return NULL;
    }
    if (metadata != NULL) request.metadata = &data;
    const holder_resource *resource = NULL;
    holder_error *error = NULL;
    const int result = holder_update_resource(self->context, project_id, resource_id, &request,
                                               arena, &resource, &error);
    free_resource_metadata(data);
    return finish_resource_record(self, result, resource, error, arena);
}

static PyObject *
read_resource_list(ContextObject *self, const char *project_id, const char *card_id)
{
    if (!ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_resource_list *resources = NULL;
    holder_error *error = NULL;
    const int result = card_id == NULL
        ? holder_list_resources(self->context, project_id, arena, &resources, &error)
        : holder_list_card_resources(self->context, project_id, card_id, arena, &resources, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = resource_list_record(resources);
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_list_resources(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    static char *keywords[] = {"project_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:list_resources", keywords, &project_id)) {
        return NULL;
    }
    return read_resource_list(self, project_id, NULL);
}

static PyObject *
Context_list_card_resources(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    const char *card_id;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:list_card_resources", keywords,
                                    &project_id, &card_id)) {
        return NULL;
    }
    return read_resource_list(self, project_id, card_id);
}

static PyObject *
change_card_resource(ContextObject *self, PyObject *args, PyObject *kwargs, bool attach)
{
    const char *project_id, *card_id, *resource_id;
    static char *keywords[] = {"project_id", "card_id", "resource_id", NULL};
    const char *format = attach ? "sss:attach_card_resource" : "sss:detach_card_resource";
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, format, keywords,
                                    &project_id, &card_id, &resource_id) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_resource_list *resources = NULL;
    holder_error *error = NULL;
    const int result = attach
        ? holder_attach_card_resource(self->context, project_id, card_id, resource_id, arena,
                                      &resources, &error)
        : holder_detach_card_resource(self->context, project_id, card_id, resource_id, arena,
                                      &resources, &error);
    PyObject *records = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        records = resource_list_record(resources);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_attach_card_resource(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return change_card_resource(self, args, kwargs, true);
}

static PyObject *
Context_detach_card_resource(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return change_card_resource(self, args, kwargs, false);
}

static PyObject *
storage_location_record(const holder_project_storage_location *location)
{
    const char *provider;
    switch (location->provider) {
    case HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_LOCAL_DIRECTORY:
        provider = "local_directory";
        break;
    case HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_S3_COMPATIBLE:
        provider = "s3_compatible";
        break;
    case HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_GOOGLE_DRIVE:
        provider = "google-drive";
        break;
    default:
        PyErr_SetString(PyExc_ValueError, "Unknown Holder storage location provider");
        return NULL;
    }
    PyObject *configuration = PyDict_New();
    if (configuration == NULL) return NULL;
    for (size_t i = 0; i < location->configuration.count; ++i) {
        const holder_location_configuration_entry *entry = &location->configuration.items[i];
        if (put_text(configuration, entry->key, entry->values) < 0) {
            Py_DECREF(configuration);
            return NULL;
        }
    }
    PyObject *record = Py_BuildValue("{s:s,s:s,s:s,s:s,s:O,s:O,s:s,s:L,s:L}",
        "location_id", location->location_id, "project_id", location->project_id,
        "name", location->name, "provider", provider, "configuration", configuration,
        "bound", location->bound ? Py_True : Py_False, "binding_preview", location->binding_preview,
        "created_at", (long long)location->created_at, "updated_at", (long long)location->updated_at);
    Py_DECREF(configuration);
    return record;
}

static PyObject *
finish_storage_location_record(ContextObject *self, int result,
                               const holder_project_storage_location *location,
                               holder_error *error, holder_arena *arena)
{
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = storage_location_record(location);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_list_storage_locations(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    static char *keywords[] = {"project_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:list_storage_locations", keywords,
                                    &project_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_storage_location_list *locations = NULL;
    holder_error *error = NULL;
    const int result = holder_list_storage_locations(self->context, project_id, arena,
                                                     &locations, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = PyList_New(0);
    if (records != NULL) {
        for (size_t i = 0; i < locations->data.count; ++i) {
            if (append_record(records, storage_location_record(&locations->data.items[i])) < 0) {
                Py_CLEAR(records);
                break;
            }
        }
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_get_storage_location(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *location_id;
    static char *keywords[] = {"location_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:get_storage_location", keywords,
                                    &location_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_project_storage_location *location = NULL;
    holder_error *error = NULL;
    const int result = holder_get_storage_location(self->context, location_id, arena,
                                                   &location, &error);
    return finish_storage_location_record(self, result, location, error, arena);
}

static PyObject *
Context_create_local_storage_location(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    holder_new_storage_location request = {0};
    request.provider = HOLDER_NEW_STORAGE_LOCATION_PROVIDER_LOCAL_DIRECTORY;
    static char *keywords[] = {"project_id", "name", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:create_local_storage_location", keywords,
                                    &request.project_id, &request.name) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_project_storage_location *location = NULL;
    holder_error *error = NULL;
    const int result = holder_create_storage_location(self->context, &request, arena,
                                                      &location, &error);
    return finish_storage_location_record(self, result, location, error, arena);
}

static PyObject *
Context_rename_storage_location(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *location_id;
    holder_storage_location_update request = {0};
    static char *keywords[] = {"location_id", "name", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:rename_storage_location", keywords,
                                    &location_id, &request.name) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_project_storage_location *location = NULL;
    holder_error *error = NULL;
    const int result = holder_update_storage_location(self->context, location_id, &request, arena,
                                                      &location, &error);
    return finish_storage_location_record(self, result, location, error, arena);
}

static PyObject *
Context_delete_storage_location(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *location_id;
    static char *keywords[] = {"location_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:delete_storage_location", keywords,
                                    &location_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_location_delete_result *deleted = NULL;
    holder_error *error = NULL;
    const int result = holder_delete_storage_location(self->context, location_id, arena,
                                                      &deleted, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *id = PyUnicode_FromString(deleted->location_id);
    holder_arena_free(arena);
    return id;
}

static PyObject *
Context_import_asset_file(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    holder_asset_import_request request = {0};
    static char *keywords[] = {"project_id", "card_id", "location_id", "source_path", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ssss:import_asset_file", keywords,
                                    &request.project_id, &request.card_id, &request.location_id,
                                    &request.source_path) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_asset_import *asset = NULL;
    holder_error *error = NULL;
    const int result = holder_import_asset_file(self->context, &request, arena, &asset, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = Py_BuildValue("{s:s,s:s,s:O,s:O}",
        "resource_id", asset->resource_id, "asset_id", asset->asset_id,
        "duplicate_reused", asset->duplicate_reused ? Py_True : Py_False,
        "link_created", asset->link_created ? Py_True : Py_False);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_retrieve_asset_file(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *resource_id, *asset_id, *placement_id, *destination_path;
    static char *keywords[] = {"resource_id", "asset_id", "placement_id", "destination_path", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sszs:retrieve_asset_file", keywords,
                                    &resource_id, &asset_id, &placement_id, &destination_path) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_asset_file *file = NULL;
    holder_error *error = NULL;
    const int result = holder_retrieve_asset_file(self->context, resource_id, asset_id,
        placement_id, destination_path, arena, &file, &error);
    holder_arena_free(arena);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        return NULL;
    }
    holder_error_destroy(error);
    Py_RETURN_NONE;
}

static PyObject *
history_page_record(const char *head_oid, const char *key, PyObject *items,
                    const char *next_cursor, bool scan_limited)
{
    return Py_BuildValue("{s:s,s:O,s:s,s:O}", "head_oid", head_oid, key, items,
        "next_cursor", next_cursor, "scan_limited", scan_limited ? Py_True : Py_False);
}

static const struct {
    const char *name;
    holder_history_affected_object_kind affected_kind;
    holder_list_project_history_kind filter;
} project_history_kinds[] = {
    {"card", HOLDER_HISTORY_AFFECTED_OBJECT_KIND_CARD, HOLDER_LIST_PROJECT_HISTORY_KIND_CARD},
    {"resource", HOLDER_HISTORY_AFFECTED_OBJECT_KIND_RESOURCE, HOLDER_LIST_PROJECT_HISTORY_KIND_RESOURCE},
    {"location", HOLDER_HISTORY_AFFECTED_OBJECT_KIND_LOCATION, HOLDER_LIST_PROJECT_HISTORY_KIND_LOCATION},
    {"ai_data", HOLDER_HISTORY_AFFECTED_OBJECT_KIND_AI_DATA, HOLDER_LIST_PROJECT_HISTORY_KIND_AI_DATA},
    {"project_settings", HOLDER_HISTORY_AFFECTED_OBJECT_KIND_PROJECT_SETTINGS,
                         HOLDER_LIST_PROJECT_HISTORY_KIND_PROJECT_SETTINGS},
    {"unknown", HOLDER_HISTORY_AFFECTED_OBJECT_KIND_UNKNOWN, HOLDER_LIST_PROJECT_HISTORY_KIND_UNKNOWN},
};

static const char *
history_affected_kind_name(holder_history_affected_object_kind kind)
{
    for (size_t i = 0; i < sizeof project_history_kinds / sizeof *project_history_kinds; ++i) {
        if (project_history_kinds[i].affected_kind == kind) return project_history_kinds[i].name;
    }
    PyErr_SetString(PyExc_ValueError, "Unknown Holder history object kind");
    return NULL;
}

static PyObject *
history_affected_path_record(const holder_history_affected_path *path)
{
    PyObject *record = Py_BuildValue("{s:s}", "path", path->path);
    if (record != NULL && ((path->title != NULL && put_text(record, "title", path->title) < 0) ||
                           (path->detail != NULL && put_text(record, "detail", path->detail) < 0))) {
        Py_CLEAR(record);
    }
    return record;
}

static PyObject *
history_affected_object_record(const holder_history_affected_object *object)
{
    const char *kind = history_affected_kind_name(object->kind);
    if (kind == NULL) return NULL;
    PyObject *items = PyList_New(0);
    if (items == NULL) return NULL;
    for (size_t i = 0; i < object->items.count; ++i) {
        if (append_record(items, history_affected_path_record(&object->items.items[i])) < 0) {
            Py_DECREF(items);
            return NULL;
        }
    }
    PyObject *record = Py_BuildValue("{s:s,s:O}", "kind", kind, "items", items);
    Py_DECREF(items);
    if (record != NULL && put_string_list(record, "paths", object->paths) < 0) {
        Py_CLEAR(record);
    }
    return record;
}

static int
put_history_attribution(PyObject *record, const holder_history_attribution *match)
{
    if (match == NULL) return 0;
    if (record == NULL) return -1;
    const char *state;
    switch (match->state) {
        case HOLDER_HISTORY_ATTRIBUTION_STATE_RESOLVED: state = "resolved"; break;
        case HOLDER_HISTORY_ATTRIBUTION_STATE_AMBIGUOUS: state = "ambiguous"; break;
        case HOLDER_HISTORY_ATTRIBUTION_STATE_UNKNOWN: state = "unknown"; break;
        case HOLDER_HISTORY_ATTRIBUTION_STATE_MIXED: state = "mixed"; break;
        default:
            PyErr_SetString(PyExc_ValueError, "invalid history attribution state");
            return -1;
    }
    PyObject *value = Py_BuildValue("{s:s,s:z,s:z}", "state", state,
        "identity_id", match->identity_id, "display_name", match->display_name);
    if (value == NULL) return -1;
    int result = PyDict_SetItemString(record, "attribution", value);
    Py_DECREF(value);
    return result;
}

static PyObject *
project_activity_record(const holder_project_activity *activity)
{
    PyObject *objects = PyList_New(0);
    if (objects == NULL) return NULL;
    for (size_t i = 0; i < activity->affected_objects.count; ++i) {
        if (append_record(objects, history_affected_object_record(&activity->affected_objects.items[i])) < 0) {
            Py_DECREF(objects);
            return NULL;
        }
    }
    PyObject *record = Py_BuildValue("{s:s,s:{s:s,s:s,s:z},s:L,s:L,s:s,s:O,s:O}",
        "oid", activity->oid, "author", "name", activity->author.name, "email", activity->author.email,
        "username", activity->author.username,
        "authored_at", (long long)activity->authored_at, "committed_at", (long long)activity->committed_at,
        "message", activity->message, "affected_objects", objects,
        "is_merge", activity->is_merge ? Py_True : Py_False);
    Py_DECREF(objects);
    if (record != NULL && (put_string_list(record, "parent_oids", activity->parent_oids) < 0 ||
                           put_history_attribution(PyDict_GetItemString(record, "author"), activity->author.attribution) < 0)) {
        Py_CLEAR(record);
    }
    return record;
}

static PyObject *
project_history_page_record(const holder_project_history_page *page)
{
    PyObject *activities = PyList_New(0);
    if (activities == NULL) return NULL;
    for (size_t i = 0; i < page->activities.count; ++i) {
        if (append_record(activities, project_activity_record(&page->activities.items[i])) < 0) {
            Py_DECREF(activities);
            return NULL;
        }
    }
    PyObject *record = history_page_record(page->head_oid, "activities", activities,
                                           page->next_cursor, page->scan_limited);
    Py_DECREF(activities);
    return record;
}

static PyObject *
Context_list_project_history(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *cursor = NULL, *kind = NULL;
    int requested_limit = 50;
    static char *keywords[] = {"project_id", "limit", "cursor", "kind", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s|$izz:list_project_history", keywords,
                                    &project_id, &requested_limit, &cursor, &kind) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_list_project_history_kind selected = HOLDER_LIST_PROJECT_HISTORY_KIND_NONE;
    if (kind != NULL) {
        for (size_t i = 0; i < sizeof project_history_kinds / sizeof *project_history_kinds; ++i) {
            if (strcmp(kind, project_history_kinds[i].name) == 0) {
                selected = project_history_kinds[i].filter;
                break;
            }
        }
        if (selected == HOLDER_LIST_PROJECT_HISTORY_KIND_NONE) {
            PyErr_SetString(PyExc_ValueError, "Unknown Holder history object kind");
            return NULL;
        }
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const int32_t limit = requested_limit;
    const holder_project_history_page *page = NULL;
    holder_error *error = NULL;
    const int result = holder_list_project_history(self->context, project_id, &limit, cursor,
                                                   selected, arena, &page, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = project_history_page_record(page);
    holder_arena_free(arena);
    return record;
}

static PyObject *
resource_history_page_record(const holder_resource_history_page *page)
{
    PyObject *revisions = PyList_New(0);
    if (revisions == NULL) return NULL;
    for (size_t i = 0; i < page->revisions.count; ++i) {
        const holder_resource_history_revision *item = &page->revisions.items[i];
        PyObject *record = Py_BuildValue("{s:s,s:{s:s,s:s,s:z},s:L,s:s}",
            "oid", item->oid, "author", "name", item->author.name, "email", item->author.email,
            "username", item->author.username,
            "committed_at", (long long)item->committed_at, "message", item->message);
        if (record != NULL &&
            (put_history_attribution(PyDict_GetItemString(record, "author"), item->author.attribution) < 0 ||
             (item->authored_at != NULL && put_int64(record, "authored_at", *item->authored_at) < 0))) {
            Py_CLEAR(record);
        }
        if (append_record(revisions, record) < 0) {
            Py_DECREF(revisions);
            return NULL;
        }
    }
    PyObject *record = history_page_record(page->head_oid, "revisions", revisions,
                                          page->next_cursor, page->scan_limited);
    Py_DECREF(revisions);
    return record;
}

static PyObject *
Context_list_resource_history(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *resource_id, *cursor = NULL;
    int requested_limit = 50;
    static char *keywords[] = {"project_id", "resource_id", "limit", "cursor", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$iz:list_resource_history", keywords,
                                    &project_id, &resource_id, &requested_limit, &cursor) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const int32_t limit = requested_limit;
    const holder_resource_history_page *page = NULL;
    holder_error *error = NULL;
    const int result = holder_list_resource_history(self->context, project_id, resource_id,
                                                    &limit, cursor, arena, &page, &error);
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = resource_history_page_record(page);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
resource_history_snapshot_record(const holder_resource_history_snapshot *snapshot)
{
    PyObject *version = Py_NewRef(Py_None);
    const holder_resource_history_metadata *data = snapshot->snapshot;
    if (data != NULL) {
        Py_DECREF(version);
        PyObject *metadata = resource_metadata_record(data->metadata);
        if (metadata == NULL) return NULL;
        version = Py_BuildValue("{s:s,s:s,s:O}",
            "type", data->type, "label", data->label, "metadata", metadata);
        Py_DECREF(metadata);
        if (version == NULL) return NULL;
    }
    PyObject *record = Py_BuildValue("{s:s,s:s,s:O}",
        "resource_id", snapshot->resource_id, "oid", snapshot->oid, "snapshot", version);
    Py_DECREF(version);
    return record;
}

static PyObject *
Context_get_resource_history_snapshot(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *resource_id, *oid;
    static char *keywords[] = {"project_id", "resource_id", "oid", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:get_resource_history_snapshot", keywords,
                                    &project_id, &resource_id, &oid) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_resource_history_snapshot *snapshot = NULL;
    holder_error *error = NULL;
    const int result = holder_get_resource_history_snapshot(self->context, project_id, resource_id,
                                                            oid, arena, &snapshot, &error);
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = resource_history_snapshot_record(snapshot);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_restore_resource_history_snapshot(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *resource_id, *oid;
    static char *keywords[] = {"project_id", "resource_id", "oid", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:restore_resource_history_snapshot", keywords,
                                    &project_id, &resource_id, &oid) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_resource_history_restore_result *restored = NULL;
    holder_error *error = NULL;
    const int result = holder_restore_resource_history_snapshot(self->context, project_id, resource_id,
                                                                oid, arena, &restored, &error);
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = Py_BuildValue("{s:s,s:s,s:s}",
            "resource_id", restored->resource_id, "restored_from_oid", restored->restored_from_oid,
            "result_oid", restored->result_oid);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
history_save_record(const holder_card_history_save *save)
{
    PyObject *record = Py_BuildValue("{s:s,s:L,s:L,s:s}",
        "oid", save->oid, "authored_at", (long long)save->authored_at,
        "committed_at", (long long)save->committed_at, "message", save->message);
    if (record != NULL && (put_string_list(record, "parent_oids", save->parent_oids) < 0 ||
                           put_history_attribution(record, save->attribution) < 0)) {
        Py_CLEAR(record);
    }
    return record;
}

static PyObject *
history_entry_record(const holder_card_history_entry *entry)
{
    PyObject *saves = PyList_New(0);
    if (saves == NULL) return NULL;
    for (size_t i = 0; i < entry->saves.count; ++i) {
        if (append_record(saves, history_save_record(&entry->saves.items[i])) < 0) {
            Py_DECREF(saves);
            return NULL;
        }
    }
    PyObject *record = Py_BuildValue("{s:s,s:s,s:{s:s,s:s,s:z},s:L,s:L,s:s,s:s,s:i,s:O,s:O}",
        "first_oid", entry->first_oid, "last_oid", entry->last_oid,
        "author", "name", entry->author.name, "email", entry->author.email,
        "username", entry->author.username,
        "started_at", (long long)entry->started_at, "ended_at", (long long)entry->ended_at,
        "kind", entry->kind, "summary", entry->summary, "commit_count", (int)entry->commit_count,
        "is_merge", entry->is_merge ? Py_True : Py_False, "saves", saves);
    Py_DECREF(saves);
    if (record != NULL && (put_string_list(record, "parent_oids", entry->parent_oids) < 0 ||
                           put_string_list(record, "visible_parent_oids", entry->visible_parent_oids) < 0 ||
                           put_history_attribution(PyDict_GetItemString(record, "author"), entry->author.attribution) < 0)) {
        Py_CLEAR(record);
    }
    return record;
}

static PyObject *
card_history_page_record(const holder_card_history_page *page)
{
    PyObject *entries = PyList_New(0);
    if (entries == NULL) return NULL;
    for (size_t i = 0; i < page->entries.count; ++i) {
        if (append_record(entries, history_entry_record(&page->entries.items[i])) < 0) {
            Py_DECREF(entries);
            return NULL;
        }
    }
    PyObject *record = history_page_record(page->head_oid, "entries", entries,
                                           page->next_cursor, page->scan_limited);
    Py_DECREF(entries);
    return record;
}

static PyObject *
Context_list_card_history(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *cursor = NULL;
    int requested_limit = 50;
    static char *keywords[] = {"project_id", "card_id", "limit", "cursor", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$iz:list_card_history", keywords,
                                    &project_id, &card_id, &requested_limit, &cursor) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const int32_t limit = requested_limit;
    const holder_card_history_page *page = NULL;
    holder_error *error = NULL;
    const int result = holder_list_card_history(self->context, project_id, card_id, &limit, cursor,
                                                arena, &page, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = card_history_page_record(page);
    holder_arena_free(arena);
    return record;
}

static PyObject *
history_version_record(const holder_card_history_version *version)
{
    return Py_BuildValue("{s:O,s:s,s:s,s:s}",
        "exists", version->exists ? Py_True : Py_False, "oid", version->oid,
        "title", version->title, "body", version->body);
}

static PyObject *
Context_get_card_history_snapshot(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *oid;
    static char *keywords[] = {"project_id", "card_id", "oid", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:get_card_history_snapshot", keywords,
                                    &project_id, &card_id, &oid) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_history_snapshot *snapshot = NULL;
    holder_error *error = NULL;
    const int result = holder_get_card_history_snapshot(self->context, project_id, card_id, oid,
                                                        arena, &snapshot, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *version = history_version_record(&snapshot->snapshot);
    PyObject *record = version == NULL ? NULL : Py_BuildValue("{s:s,s:O}",
        "card_id", snapshot->card_id, "snapshot", version);
    Py_XDECREF(version);
    holder_arena_free(arena);
    return record;
}

static PyObject *
history_diff_line_record(const holder_card_history_diff_line *line)
{
    PyObject *record = Py_BuildValue("{s:s,s:s}", "origin", line->origin, "text", line->text);
    if (record != NULL && (put_optional_int64(record, "old_line", line->old_line) < 0 ||
                           put_optional_int64(record, "new_line", line->new_line) < 0)) {
        Py_CLEAR(record);
    }
    return record;
}

static PyObject *
history_comparison_record(const holder_card_history_comparison *comparison)
{
    PyObject *lines = PyList_New(0);
    if (lines == NULL) return NULL;
    PyObject *before = NULL, *after = NULL, *record = NULL;
    for (size_t i = 0; i < comparison->lines.count; ++i) {
        if (append_record(lines, history_diff_line_record(&comparison->lines.items[i])) < 0) {
            goto finish;
        }
    }
    before = history_version_record(&comparison->before);
    if (before == NULL) goto finish;
    after = history_version_record(&comparison->after);
    if (after == NULL) goto finish;
    record = Py_BuildValue("{s:O,s:O,s:s,s:O,s:O}",
        "before", before, "after", after, "summary", comparison->summary, "lines", lines,
        "truncated", comparison->truncated ? Py_True : Py_False);
    if (record != NULL && (put_string_list(record, "added_tags", comparison->added_tags) < 0 ||
                           put_string_list(record, "removed_tags", comparison->removed_tags) < 0)) {
        Py_CLEAR(record);
    }

finish:
    Py_XDECREF(before);
    Py_XDECREF(after);
    Py_DECREF(lines);
    return record;
}

static PyObject *
Context_compare_card_history(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *to_oid, *from_oid = NULL;
    const char *mode = "since";
    static char *keywords[] = {"project_id", "card_id", "to_oid", "from_oid", "mode", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss|$zs:compare_card_history", keywords,
                                    &project_id, &card_id, &to_oid, &from_oid, &mode) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_compare_card_history_mode selected;
    if (strcmp(mode, "since") == 0) {
        selected = HOLDER_COMPARE_CARD_HISTORY_MODE_SINCE;
    } else if (strcmp(mode, "change") == 0) {
        selected = HOLDER_COMPARE_CARD_HISTORY_MODE_CHANGE;
    } else {
        PyErr_SetString(PyExc_ValueError, "mode must be 'since' or 'change'");
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_history_comparison *comparison = NULL;
    holder_error *error = NULL;
    const int result = holder_compare_card_history(self->context, project_id, card_id, to_oid,
                                                   from_oid, selected, arena, &comparison, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = history_comparison_record(comparison);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_restore_card_history_snapshot(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *oid;
    static char *keywords[] = {"project_id", "card_id", "oid", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:restore_card_history_snapshot", keywords,
                                    &project_id, &card_id, &oid) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_history_restore_result *restored = NULL;
    holder_error *error = NULL;
    const int result = holder_restore_card_history_snapshot(self->context, project_id, card_id, oid,
                                                            arena, &restored, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = Py_BuildValue("{s:s,s:s,s:s,s:s,s:L}",
        "card_id", restored->card_id, "restored_from_oid", restored->restored_from_oid,
        "result_oid", restored->result_oid, "title", restored->title,
        "updated_at", (long long)restored->updated_at);
    if (record != NULL && put_optional_int64(record, "deleted_at", restored->deleted_at) < 0) {
        Py_CLEAR(record);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
move_card(ContextObject *self, const char *project_id, const char *card_id,
          const holder_card_move *move, bool complete_record)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_move_card(self->context, project_id, card_id,
                                        move, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = complete_record ? full_card_record(card) :
        card_record(card->card_id, card->project_id, card->title, card->rel_path,
            card->parent_card_id, card->sort_key, card->created_at, card->updated_at,
            card->deleted_at, card->card_type, NULL);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_move_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    const char *intent = NULL;
    const char *target_card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", "intent", "target_card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ssss:move_card", keywords,
                                    &project_id, &card_id, &intent, &target_card_id) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_card_move move = {0};
    if (strcmp(intent, "into") == 0) move.intent = HOLDER_CARD_MOVE_INTENT_INTO;
    else if (strcmp(intent, "before") == 0) move.intent = HOLDER_CARD_MOVE_INTENT_BEFORE;
    else if (strcmp(intent, "after") == 0) move.intent = HOLDER_CARD_MOVE_INTENT_AFTER;
    else {
        PyErr_SetString(PyExc_ValueError, "intent must be into, before or after");
        return NULL;
    }
    move.target_card_id = target_card_id;
    return move_card(self, project_id, card_id, &move, false);
}

static PyObject *
Context_move_card_record(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *intent;
    const char *parent = NULL;
    holder_card_move move = {0};
    static char *keywords[] = {
        "project_id", "card_id", "intent", "target_card_id", "parent_card_id", NULL
    };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss|$sz:move_card", keywords,
                                    &project_id, &card_id, &intent, &move.target_card_id,
                                    &parent) || !ensure_context_open(self)) return NULL;

    static const struct {
        const char *name;
        holder_card_move_intent intent;
    } intents[] = {
        {"into", HOLDER_CARD_MOVE_INTENT_INTO},
        {"before", HOLDER_CARD_MOVE_INTENT_BEFORE},
        {"after", HOLDER_CARD_MOVE_INTENT_AFTER},
        {"left", HOLDER_CARD_MOVE_INTENT_LEFT},
        {"right", HOLDER_CARD_MOVE_INTENT_RIGHT},
        {"to_start", HOLDER_CARD_MOVE_INTENT_TO_START},
        {"to_end", HOLDER_CARD_MOVE_INTENT_TO_END},
        {"up_level", HOLDER_CARD_MOVE_INTENT_UP_LEVEL},
    };
    for (size_t i = 0; i < sizeof intents / sizeof intents[0]; ++i) {
        if (strcmp(intent, intents[i].name) == 0) {
            move.intent = intents[i].intent;
            break;
        }
    }
    if (move.intent == 0) {
        PyErr_SetString(PyExc_ValueError, "unknown card move intent");
        return NULL;
    }
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "parent_card_id") != NULL) {
        move.parent_card_id.change = parent == NULL ? HOLDER_CLEAR : HOLDER_SET;
        move.parent_card_id.value = parent;
    }
    return move_card(self, project_id, card_id, &move, true);
}

static PyObject *
trash_item_record(const holder_trash_item *item, bool complete_record)
{
    PyObject *record = PyDict_New();
    if (record == NULL) return NULL;
    if (put_text(record, "project_id", item->project_id) < 0 ||
        put_text(record, "card_id", item->card_id) < 0) {
        Py_DECREF(record);
        return NULL;
    }
    if (complete_record &&
        (put_text(record, "type", item->type == HOLDER_TRASH_ITEM_TYPE_CARD ? "card" : "ai_message") < 0 ||
         put_text(record, "message_id", item->message_id) < 0 ||
         put_text(record, "thread_id", item->thread_id) < 0 ||
         put_text(record, "title", item->title) < 0 ||
         put_text(record, "role", item->role) < 0 ||
         put_int64(record, "deleted_at", item->deleted_at) < 0 ||
         put_optional_int64(record, "created_at", item->created_at) < 0 ||
         put_text(record, "rel_path", item->rel_path) < 0)) {
        Py_DECREF(record);
        return NULL;
    }
    return record;
}

static PyObject *
list_trash(ContextObject *self, const char *project_id, const char *type, bool complete_record)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_trash_item_list *items = NULL;
    holder_error *error = NULL;
    const int result = holder_list_trash(self->context, project_id, type, arena, &items, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = PyList_New(0);
    if (records != NULL) for (size_t i = 0; i < items->count; ++i) {
        const holder_trash_item *item = &items->items[i];
        PyObject *record = trash_item_record(item, complete_record);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(records);
            break;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_list_trashed_cards(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    static char *keywords[] = {"project_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:list_trashed_cards", keywords,
                                    &project_id) || !ensure_context_open(self)) return NULL;
    return list_trash(self, project_id, "card", false);
}

static PyObject *
Context_list_trash(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    const char *type = NULL;
    static char *keywords[] = {"project_id", "type", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s|$z:list_trash", keywords,
                                    &project_id, &type) || !ensure_context_open(self)) return NULL;
    return list_trash(self, project_id, type, true);
}

static PyObject *
Context_empty_trash(ContextObject *self, PyObject *args)
{
    const char *project_id, *type;
    if (!PyArg_ParseTuple(args, "ss:empty_trash", &project_id, &type) ||
        !ensure_context_open(self)) return NULL;
    holder_empty_trash_type filter;
    if (strcmp(type, "card") == 0) {
        filter = HOLDER_EMPTY_TRASH_TYPE_CARD;
    } else if (strcmp(type, "ai_message") == 0) {
        filter = HOLDER_EMPTY_TRASH_TYPE_AI_MESSAGE;
    } else if (strcmp(type, "all") == 0) {
        filter = HOLDER_EMPTY_TRASH_TYPE_ALL;
    } else {
        PyErr_SetString(PyExc_ValueError, "Unknown Holder Trash type");
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_trash_empty_result *removed = NULL;
    holder_error *error = NULL;
    const int result = holder_empty_trash(self->context, project_id, filter, arena, &removed, &error);
    if (result != HOLDER_OK) raise_holder_error(self, result, error);
    else holder_error_destroy(error);
    holder_arena_free(arena);
    if (result != HOLDER_OK) return NULL;
    Py_RETURN_NONE;
}

static PyObject *
restore_card(ContextObject *self, PyObject *args, PyObject *kwargs, bool complete_record)
{
    const char *project_id = NULL, *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:restore_card", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_restore_card(self->context, project_id, card_id, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = complete_record ? full_card_record(card) :
        card_record(card->card_id, card->project_id, card->title, card->rel_path,
            card->parent_card_id, card->sort_key, card->created_at, card->updated_at,
            card->deleted_at, card->card_type, NULL);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_restore_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return restore_card(self, args, kwargs, false);
}

static PyObject *
Context_restore_card_record(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return restore_card(self, args, kwargs, true);
}

static PyObject *
trash_card(ContextObject *self, const char *project_id, const char *card_id,
           holder_trash_card_children children, bool complete_record)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_trash_card(self->context, project_id, card_id,
        children, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = complete_record ? full_card_record(card) : Py_NewRef(Py_None);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_trash_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL, *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:trash_card", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) return NULL;
    return trash_card(self, project_id, card_id, HOLDER_TRASH_CARD_CHILDREN_DEFAULT, false);
}

static PyObject *
Context_trash_card_record(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL, *card_id = NULL;
    const char *mode = "promote";
    static char *keywords[] = {"project_id", "card_id", "children", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$s:trash_card", keywords,
                                    &project_id, &card_id, &mode) ||
        !ensure_context_open(self)) return NULL;
    holder_trash_card_children children;
    if (strcmp(mode, "promote") == 0) {
        children = HOLDER_TRASH_CARD_CHILDREN_PROMOTE;
    } else if (strcmp(mode, "trash_subtree") == 0) {
        children = HOLDER_TRASH_CARD_CHILDREN_TRASH_SUBTREE;
    } else {
        PyErr_SetString(PyExc_ValueError, "children must be 'promote' or 'trash_subtree'");
        return NULL;
    }
    return trash_card(self, project_id, card_id, children, true);
}

static PyObject *
delete_trash_item(ContextObject *self, const char *project_id,
                  holder_delete_project_trash_item_type type, const char *item_id,
                  bool return_record)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_trash_delete_result *deleted = NULL;
    holder_error *error = NULL;
    const int result = holder_delete_project_trash_item(self->context, project_id,
        type, item_id, arena, &deleted, &error);
    PyObject *record = NULL;
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
    } else {
        holder_error_destroy(error);
        record = return_record
            ? Py_BuildValue("{s:s,s:s}", "card_id", deleted->card_id,
                                       "message_id", deleted->message_id)
            : Py_NewRef(Py_None);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_purge_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL, *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:purge_card", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) return NULL;
    return delete_trash_item(self, project_id, HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_CARD,
                             card_id, false);
}

static PyObject *
Context_delete_trash_item(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL, *item_id = NULL, *type = NULL;
    static char *keywords[] = {"project_id", "item_id", "type", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:delete_trash_item", keywords,
                                     &project_id, &item_id, &type) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_delete_project_trash_item_type item_type;
    if (strcmp(type, "card") == 0) {
        item_type = HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_CARD;
    } else if (strcmp(type, "ai_message") == 0) {
        item_type = HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_AI_MESSAGE;
    } else {
        PyErr_SetString(PyExc_ValueError, "Trash item type must be card or ai_message");
        return NULL;
    }
    return delete_trash_item(self, project_id, item_type, item_id, true);
}

static PyObject *
Context_list_tags(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL, *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:list_tags", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_get_card(self->context, project_id, card_id, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *tags = PyList_New((Py_ssize_t)card->tags.count);
    if (tags != NULL) for (size_t i = 0; i < card->tags.count; ++i) {
        PyObject *tag = PyUnicode_FromString(card->tags.items[i]);
        if (tag == NULL) { Py_CLEAR(tags); break; }
        PyList_SET_ITEM(tags, i, tag);
    }
    holder_arena_free(arena);
    return tags;
}

static PyObject *
Context_import_project(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_root = NULL;
    static char *keywords[] = {"project_root", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:import_project", keywords,
                                    &project_root) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_project *project = NULL;
    holder_error *error = NULL;
    const int result = holder_import_project(self->context, project_root, arena, &project, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = project_record(project->project_id, project->name, project->root_path,
        project->git_remote_url, project->git_provider, project->privacy_mode,
        project->project_key_id, project->created_at, project->updated_at,
        project->is_home, project->can_be_shared);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_list_editable_tags(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL, *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:list_editable_tags", keywords,
                                    &project_id, &card_id) || !ensure_context_open(self)) return NULL;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_get_card(self->context, project_id, card_id, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *tags = PyList_New((Py_ssize_t)card->removable_tags.count);
    if (tags != NULL) for (size_t i = 0; i < card->removable_tags.count; ++i) {
        PyObject *tag = PyUnicode_FromString(card->removable_tags.items[i]);
        if (tag == NULL) { Py_CLEAR(tags); break; }
        PyList_SET_ITEM(tags, i, tag);
    }
    holder_arena_free(arena);
    return tags;
}

static PyObject *
list_project_tags(ContextObject *self, PyObject *args, PyObject *kwargs, bool allow_missing)
{
    const char *project_id = NULL;
    static char *keywords[] = {"project_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:list_project_tags", keywords,
                                    &project_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_tag_count_list *tags = NULL;
    holder_error *error = NULL;
    const int result = holder_list_project_tags(self->context, project_id, arena, &tags, &error);
    if (allow_missing && result == HOLDER_ERROR_NOT_FOUND) {
        holder_error_destroy(error);
        holder_arena_free(arena);
        return PyList_New(0);
    }
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = PyList_New(0);
    if (records == NULL) {
        holder_arena_free(arena);
        return NULL;
    }
    for (size_t i = 0; i < tags->count; ++i) {
        PyObject *record = Py_BuildValue("{s:s,s:i}", "tag", tags->items[i].tag,
                                         "card_count", tags->items[i].card_count);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_DECREF(records);
            holder_arena_free(arena);
            return NULL;
        }
        Py_DECREF(record);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_list_project_tags(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return list_project_tags(self, args, kwargs, true);
}

static PyObject *
Context_list_project_tag_counts(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return list_project_tags(self, args, kwargs, false);
}

static PyObject *
Context_list_milestones(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:list_milestones", keywords, &project_id, &card_id) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_milestone_list *list = NULL;
    holder_error *error = NULL;
    const int result = holder_list_card_milestones(self->context, project_id, card_id, arena, &list, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *out = milestone_list_record(list);
    holder_arena_free(arena);
    return out;
}

static PyObject *
Context_add_milestone(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    PyObject *dates_object = NULL;
    const char *kind = NULL;
    const char *description = NULL;
    PyObject *people_object = NULL;
    PyObject *resolution_object = NULL;
    static char *keywords[] = {"project_id", "card_id", "dates", "kind", "description", "people", "resolution", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ssO|zzOO:add_milestone", keywords,
                                    &project_id, &card_id, &dates_object, &kind, &description, &people_object, &resolution_object) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_new_milestone request = {0};
    holder_milestone_resolution resolution;
    if (resolution_object != NULL) {
        if (!resolution_from_python(resolution_object, &resolution)) return NULL;
        request.resolution = &resolution;
    }
    holder_milestone_date *dates = NULL;
    size_t count = 0;
    if (!dates_from_python(dates_object, &dates, &count)) return NULL;
    request.dates.items = dates;
    request.dates.count = count;
    request.kind = kind;
    request.description = description;
    holder_milestone_person_list people = {0};
    if (people_object != NULL) {
        if (!people_from_python(people_object, &people)) {
            PyMem_Free(dates);
            return NULL;
        }
        request.people = &people;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) {
        PyMem_Free(dates);
        PyMem_Free((void *)people.items);
        return PyErr_NoMemory();
    }
    const holder_milestone *m = NULL;
    holder_error *error = NULL;
    const int result = holder_add_card_milestone(self->context, project_id, card_id, &request, arena, &m, &error);
    PyMem_Free(dates);
    PyMem_Free((void *)people.items);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *out = milestone_record(m->milestone_id, m->project_id, m->card_id, &m->dates, &m->people,
                                     m->resolution, m->kind, m->description, m->created_at, m->updated_at, NULL, 0);
    holder_arena_free(arena);
    return out;
}

static PyObject *
Context_update_milestone(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    const char *milestone_id = NULL;
    PyObject *changes = NULL;
    static char *keywords[] = {"project_id", "card_id", "milestone_id", "changes", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sssO:update_milestone", keywords,
                                    &project_id, &card_id, &milestone_id, &changes) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    if (!PyDict_Check(changes)) {
        PyErr_SetString(PyExc_TypeError, "changes must be a dict");
        return NULL;
    }
    holder_milestone_update update = {0};
    holder_milestone_resolution resolution;
    PyObject *resolution_object = PyDict_GetItemString(changes, "resolution");
    if (resolution_object != NULL) {
        if (!resolution_from_python(resolution_object, &resolution)) return NULL;
        update.resolution = &resolution;
    }
    holder_milestone_date_list date_list = {0};
    holder_milestone_date *dates = NULL;
    PyObject *dates_object = PyDict_GetItemString(changes, "dates");  /* Borrowed. */
    if (dates_object != NULL) {
        size_t count = 0;
        if (!dates_from_python(dates_object, &dates, &count)) return NULL;
        date_list.items = dates;
        date_list.count = count;
        update.dates = &date_list;
    }
    if (!change_from_python(changes, "kind", &update.kind) ||
        !change_from_python(changes, "description", &update.description)) {
        PyMem_Free(dates);
        return NULL;
    }
    PyObject *people_object = PyDict_GetItemString(changes, "people");
    holder_milestone_person_list people = {0};
    if (people_object != NULL) {
        if (!people_from_python(people_object, &people)) {
            PyMem_Free(dates);
            return NULL;
        }
        update.people = &people;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) {
        PyMem_Free(dates);
        PyMem_Free((void *)people.items);
        return PyErr_NoMemory();
    }
    const holder_milestone *m = NULL;
    holder_error *error = NULL;
    const int result = holder_update_card_milestone(self->context, project_id, card_id, milestone_id, &update,
                                                    arena, &m, &error);
    PyMem_Free(dates);
    PyMem_Free((void *)people.items);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *out = milestone_record(m->milestone_id, m->project_id, m->card_id, &m->dates, &m->people,
                                     m->resolution, m->kind, m->description, m->created_at, m->updated_at, NULL, 0);
    holder_arena_free(arena);
    return out;
}

static PyObject *
Context_remove_milestone(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    const char *milestone_id = NULL;
    static char *keywords[] = {"project_id", "card_id", "milestone_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss:remove_milestone", keywords,
                                    &project_id, &card_id, &milestone_id) || !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_milestone_list *list = NULL;
    holder_error *error = NULL;
    const int result = holder_remove_card_milestone(self->context, project_id, card_id, milestone_id, arena,
                                                    &list, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *out = milestone_list_record(list);
    holder_arena_free(arena);
    return out;
}

static PyObject *
milestone_query_result(ContextObject *self, int result, const holder_milestone_list *items,
                       holder_error *error, holder_arena *arena)
{
    PyObject *records = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        records = milestone_list_record(items);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return records;
}

static PyObject *
briefing_record(const holder_identity_briefing *result)
{
    PyObject *record = Py_BuildValue("{s:s,s:s,s:z,s:[],s:[]}",
        "project_id", result->project_id, "identity_id", result->identity_id,
        "viewer_id", result->viewer_id, "recent_cards", "recent_resources");
    if (record == NULL) return NULL;
    PyObject *cards = PyDict_GetItemString(record, "recent_cards");
    PyObject *resources = PyDict_GetItemString(record, "recent_resources");
    if (cards == NULL || resources == NULL) goto fail;
    for (size_t i = 0; i < result->recent_cards.count; ++i) {
        const holder_briefing_card *card = &result->recent_cards.items[i];
        if (append_record(cards, Py_BuildValue("{s:s,s:s,s:s,s:L}", "card_id", card->card_id,
            "title", card->title, "role", card->role, "updated_at", (long long)card->updated_at)) < 0)
            goto fail;
    }
    for (size_t i = 0; i < result->recent_resources.count; ++i) {
        const holder_briefing_resource *r = &result->recent_resources.items[i];
        if (append_record(resources, Py_BuildValue("{s:s,s:s,s:s,s:s,s:L}", "resource_id", r->resource_id,
            "label", r->label, "claim_id", r->claim_id, "role", r->role, "updated_at", (long long)r->updated_at)) < 0)
            goto fail;
    }
    const struct {
        const char *name;
        const holder_milestone_list *items;
    } sections[] = {
        {"recorded_days", &result->recorded_days},
        {"recorded_instants", &result->recorded_instants},
        {"unconfirmed_days", &result->unconfirmed_days},
        {"unconfirmed_instants", &result->unconfirmed_instants},
        {"upcoming_days", &result->upcoming_days},
        {"upcoming_instants", &result->upcoming_instants},
        {"responsible", &result->responsible},
        {"promised_to", &result->promised_to},
    };
    for (size_t i = 0; i < sizeof(sections) / sizeof(sections[0]); ++i) {
        PyObject *items = milestone_list_record(sections[i].items);
        if (items == NULL) goto fail;
        const int status = PyDict_SetItemString(record, sections[i].name, items);
        Py_DECREF(items);
        if (status < 0) goto fail;
    }
    if (put_string_list(record, "more", result->more) < 0) goto fail;
    return record;
fail:
    Py_DECREF(record);
    return NULL;
}

static PyObject *
Context_get_identity_briefing(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *identity_id, *since, *as_of, *until, *viewer_id = NULL;
    int limit = 5;
    static char *keywords[] = {"project_id", "identity_id", "since", "as_of", "until",
                               "viewer_id", "limit", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sssss|$zi:get_identity_briefing", keywords,
        &project_id, &identity_id, &since, &as_of, &until, &viewer_id, &limit) ||
        !ensure_context_open(self)) return NULL;

    const int32_t section_limit = limit;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_identity_briefing *result = NULL;
    holder_error *error = NULL;
    const int status = holder_get_identity_briefing(self->context, project_id, identity_id,
        since, as_of, until, viewer_id, &section_limit, arena, &result, &error);
    PyObject *record = NULL;
    if (status == HOLDER_OK) {
        holder_error_destroy(error);
        record = briefing_record(result);
    } else {
        raise_holder_error(self, status, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_list_identity_milestones(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *identity_id, *role = "any", *outcome = "any";
    const char *counterpart = NULL, *kind = NULL, *date_role = NULL;
    const char *first_day = NULL, *last_day = NULL, *cursor = NULL;
    PyObject *start = Py_None, *end = Py_None;
    int limit = 100;
    static char *keywords[] = {"project_id", "identity_id", "role", "counterpart_id", "outcome",
        "kind", "date_role", "first_day", "last_day", "first_instant", "last_instant", "limit",
        "cursor", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$szszzzzOOiz:list_identity_milestones",
        keywords, &project_id, &identity_id, &role, &counterpart, &outcome, &kind, &date_role,
        &first_day, &last_day, &start, &end, &limit, &cursor) || !ensure_context_open(self)) return NULL;

    holder_list_identity_milestones_role match_role = HOLDER_LIST_IDENTITY_MILESTONES_ROLE_ANY;
    if (strcmp(role, "responsible") == 0) match_role = HOLDER_LIST_IDENTITY_MILESTONES_ROLE_RESPONSIBLE;
    else if (strcmp(role, "promised_to") == 0) match_role = HOLDER_LIST_IDENTITY_MILESTONES_ROLE_PROMISED_TO;
    else if (strcmp(role, "participant") == 0) match_role = HOLDER_LIST_IDENTITY_MILESTONES_ROLE_PARTICIPANT;
    else if (strcmp(role, "any") != 0) return PyErr_Format(PyExc_ValueError, "Invalid milestone role");

    holder_list_identity_milestones_outcome match_outcome = HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_ANY;
    if (strcmp(outcome, "outstanding") == 0) match_outcome = HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_OUTSTANDING;
    else if (strcmp(outcome, "completed") == 0) match_outcome = HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_COMPLETED;
    else if (strcmp(outcome, "cancelled") == 0) match_outcome = HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_CANCELLED;
    else if (strcmp(outcome, "skipped") == 0) match_outcome = HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_SKIPPED;
    else if (strcmp(outcome, "any") != 0) return PyErr_Format(PyExc_ValueError, "Invalid milestone outcome");

    const int64_t first = start == Py_None ? 0 : PyLong_AsLongLong(start);
    if (PyErr_Occurred()) return NULL;
    const int64_t last = end == Py_None ? 0 : PyLong_AsLongLong(end);
    if (PyErr_Occurred()) return NULL;
    const int32_t page_limit = limit;
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_milestone_page *page = NULL;
    holder_error *error = NULL;
    const int result = holder_list_identity_milestones(self->context, project_id, identity_id,
        match_role, counterpart, match_outcome, kind, date_role, first_day, last_day,
        start == Py_None ? NULL : &first, end == Py_None ? NULL : &last, &page_limit, cursor,
        arena, &page, &error);
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = Py_BuildValue("{s:N,s:z}", "items", milestone_list_record(&page->items),
                               "next_cursor", page->next_cursor);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_list_milestones_by_day(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *first_day, *last_day;
    const char *role = NULL;
    static char *keywords[] = {"project_id", "first_day", "last_day", "role", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss|$z:list_milestones_by_day", keywords,
        &project_id, &first_day, &last_day, &role) || !ensure_context_open(self)) return NULL;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_milestone_list *items = NULL;
    holder_error *error = NULL;
    const int result = holder_list_milestones_by_day(self->context, project_id, first_day,
        last_day, role, arena, &items, &error);
    return milestone_query_result(self, result, items, error, arena);
}

static PyObject *
Context_list_milestones_by_instant(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    long long first_instant, last_instant;
    const char *role = NULL;
    static char *keywords[] = {"project_id", "first_instant", "last_instant", "role", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sLL|$z:list_milestones_by_instant", keywords,
        &project_id, &first_instant, &last_instant, &role) || !ensure_context_open(self)) return NULL;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_milestone_list *items = NULL;
    holder_error *error = NULL;
    const int result = holder_list_milestones_by_instant(self->context, project_id,
        first_instant, last_instant, role, arena, &items, &error);
    return milestone_query_result(self, result, items, error, arena);
}

static PyObject *
card_metadata_list_record(const holder_card_metadata_list *cards)
{
    PyObject *records = PyList_New(0);
    if (records == NULL) return NULL;
    for (size_t i = 0; i < cards->count; ++i) {
        const holder_card_metadata *card = &cards->items[i];
        PyObject *record = card_record(card->card_id, card->project_id, card->title,
            card->rel_path, card->parent_card_id, card->sort_key, card->created_at,
            card->updated_at, card->deleted_at, card->card_type, NULL);
        if (record == NULL || PyList_Append(records, record) < 0) {
            Py_XDECREF(record);
            Py_DECREF(records);
            return NULL;
        }
        Py_DECREF(record);
    }
    return records;
}

static PyObject *
calendar_record(const holder_calendar *calendar, PyObject *milestones)
{
    PyObject *created = card_metadata_list_record(&calendar->created_cards);
    if (created == NULL) return NULL;
    PyObject *updated = card_metadata_list_record(&calendar->updated_cards);
    PyObject *record = NULL;
    if (updated != NULL) {
        record = Py_BuildValue("{s:O,s:O,s:O}", "milestones", milestones,
            "created_cards", created, "updated_cards", updated);
    }
    Py_DECREF(created);
    Py_XDECREF(updated);
    return record;
}

static PyObject *
get_calendar(ContextObject *self, PyObject *args, PyObject *kwargs, bool complete_record)
{
    const char *project_id = NULL;
    const char *first_day = NULL;
    const char *last_day = NULL;
    const char *time_zone = NULL;
    int include_cards = 1;
    static char *keywords[] = {"project_id", "first_day", "last_day", "time_zone", "include_cards", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss|zp:calendar_milestones", keywords,
                                    &project_id, &first_day, &last_day, &time_zone, &include_cards) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_calendar *calendar = NULL;
    holder_error *error = NULL;
    const bool with_cards = include_cards != 0;
    const int result = holder_get_calendar(self->context, project_id, first_day, last_day, time_zone,
                                           &with_cards, arena, &calendar, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *out = PyList_New(0);
    for (size_t i = 0; out != NULL && i < calendar->milestones.count; ++i) {
        const holder_calendar_milestone *m = &calendar->milestones.items[i];
        PyObject *record = milestone_record(m->milestone_id, m->project_id, m->card_id, &m->dates, &m->people,
                                            m->resolution, m->kind, m->description, m->created_at, m->updated_at, m->card_title, 1);
        if (record == NULL || PyList_Append(out, record) < 0) {
            Py_XDECREF(record);
            Py_CLEAR(out);
            break;
        }
        Py_DECREF(record);
    }
    if (out != NULL && complete_record) {
        PyObject *record = calendar_record(calendar, out);
        Py_DECREF(out);
        out = record;
    }
    holder_arena_free(arena);
    return out;
}

static PyObject *
Context_calendar_milestones(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return get_calendar(self, args, kwargs, false);
}

static PyObject *
Context_get_calendar(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return get_calendar(self, args, kwargs, true);
}

typedef int (*tag_mutation)(holder_context *, const char *, const char *, const char *,
                            holder_arena *, const holder_card **, holder_error **);

static PyObject *
mutate_tag(ContextObject *self, PyObject *args, PyObject *kwargs, tag_mutation operation, bool complete_record)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    const char *tag = NULL;
    static char *keywords[] = {"project_id", "card_id", "tag", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sss", keywords,
                                    &project_id, &card_id, &tag) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = operation(self->context, project_id, card_id, tag, arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = complete_record ? full_card_record(card) : Py_NewRef(Py_None);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_add_tag(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return mutate_tag(self, args, kwargs, holder_add_card_tag, false);
}

static PyObject *
Context_remove_tag(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return mutate_tag(self, args, kwargs, holder_remove_card_tag, false);
}

static PyObject *
Context_add_card_tag(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return mutate_tag(self, args, kwargs, holder_add_card_tag, true);
}

static PyObject *
Context_remove_card_tag(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    return mutate_tag(self, args, kwargs, holder_remove_card_tag, true);
}

static PyObject *
Context_cards_with_tag(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *tag = NULL;
    static char *keywords[] = {"project_id", "tag", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss:cards_with_tag", keywords,
                                    &project_id, &tag) || !ensure_context_open(self)) {
        return NULL;
    }
    PyObject *records = PyList_New(0);
    if (records == NULL) return NULL;
    PyObject *cursor = NULL;
    for (;;) {
        holder_arena *arena = holder_arena_new();
        if (arena == NULL) {
            Py_XDECREF(cursor);
            Py_DECREF(records);
            return PyErr_NoMemory();
        }
        holder_list_cards_parent parent = {0};
        const holder_card_list_item_page *page = NULL;
        holder_error *error = NULL;
        const int result = holder_list_cards(self->context, project_id, parent, tag,
            HOLDER_LIST_CARDS_ORDER_UPDATED_DESC, NULL,
            cursor == NULL ? NULL : PyBytes_AsString(cursor), false, false,
            HOLDER_LIST_CARDS_CARD_TYPE_NONE, arena, &page, &error);
        if (result == HOLDER_ERROR_NOT_FOUND) {
            holder_error_destroy(error);
            holder_arena_free(arena);
            Py_XDECREF(cursor);
            return records;
        }
        if (result != HOLDER_OK) {
            raise_holder_error(self, result, error);
            holder_arena_free(arena);
            Py_XDECREF(cursor);
            Py_DECREF(records);
            return NULL;
        }
        holder_error_destroy(error);
        for (size_t i = 0; i < page->items.count; ++i) {
            const holder_card_list_item *card = &page->items.items[i];
            PyObject *record = Py_BuildValue("{s:s,s:s}", "card_id", card->card_id,
                                              "title", card->title);
            if (record == NULL || PyList_Append(records, record) < 0) {
                Py_XDECREF(record);
                holder_arena_free(arena);
                Py_XDECREF(cursor);
                Py_DECREF(records);
                return NULL;
            }
            Py_DECREF(record);
        }
        PyObject *next_cursor = page->next_cursor == NULL ? NULL : PyBytes_FromString(page->next_cursor);
        holder_arena_free(arena);
        Py_XDECREF(cursor);
        if (next_cursor == NULL) {
            if (PyErr_Occurred()) {
                Py_DECREF(records);
                return NULL;
            }
            return records;
        }
        cursor = next_cursor;
    }
}

static PyObject *
add_card_link(ContextObject *self, const char *project_id, const char *from_card_id,
              const holder_new_link *link, bool return_record)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_link *created = NULL;
    holder_error *error = NULL;
    const int result = holder_add_card_link(self->context, project_id, from_card_id,
        link, arena, &created, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *record = return_record ? link_record(created) : Py_NewRef(Py_None);
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_add_link(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *from_card_id = NULL;
    const char *target_project_id = NULL;
    const char *to_card_id = NULL;
    const char *kind = NULL;
    const char *label = NULL;
    static char *keywords[] = {"project_id", "from_card_id", "target_project_id", "to_card_id", "kind", "label", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sszss|z:add_link", keywords,
                                    &project_id, &from_card_id, &target_project_id,
                                    &to_card_id, &kind, &label)) {
        return NULL;
    }
    if (!ensure_context_open(self)) {
        return NULL;
    }
    holder_new_link link = {0};
    link.target_type = HOLDER_NEW_LINK_TARGET_TYPE_CARD;
    link.target_id = to_card_id;
    link.target_project_id = target_project_id;
    link.kind = kind;
    link.label = label;
    return add_card_link(self, project_id, from_card_id, &link, false);
}

static PyObject *
remove_card_link(ContextObject *self, const char *project_id, const char *from_card_id,
                 holder_remove_card_link_target_type target_type, const char *to_card_id,
                 const char *kind, const char *target_project_id, bool return_records)
{
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_link_list *remaining = NULL;
    holder_error *error = NULL;
    const int result = holder_remove_card_link(self->context, project_id,
        from_card_id, target_type, to_card_id,
        kind, target_project_id, arena, &remaining, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *records = return_records ? link_list_record(remaining) : Py_NewRef(Py_None);
    holder_arena_free(arena);
    return records;
}

static PyObject *
Context_remove_link(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *from_card_id = NULL;
    const char *target_project_id = NULL;
    const char *to_card_id = NULL;
    const char *kind = NULL;
    static char *keywords[] = {"project_id", "from_card_id", "target_project_id", "to_card_id", "kind", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "sszss:remove_link", keywords,
                                    &project_id, &from_card_id, &target_project_id,
                                    &to_card_id, &kind)) {
        return NULL;
    }
    if (!ensure_context_open(self)) {
        return NULL;
    }
    return remove_card_link(self, project_id, from_card_id, HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_CARD,
        to_card_id, kind, target_project_id, false);
}

typedef struct {
    const char *name;
    holder_new_link_target_type add;
    holder_remove_card_link_target_type remove;
} link_target_type;

static const link_target_type *
parse_link_target_type(const char *name)
{
    static const link_target_type targets[] = {
        {"card", HOLDER_NEW_LINK_TARGET_TYPE_CARD, HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_CARD},
        {"ai_message", HOLDER_NEW_LINK_TARGET_TYPE_AI_MESSAGE, HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_AI_MESSAGE},
        {"ai_thread", HOLDER_NEW_LINK_TARGET_TYPE_AI_THREAD, HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_AI_THREAD},
        {"resource", HOLDER_NEW_LINK_TARGET_TYPE_RESOURCE, HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_RESOURCE},
        {"identity", HOLDER_NEW_LINK_TARGET_TYPE_IDENTITY, HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_IDENTITY},
    };
    for (size_t i = 0; i < sizeof targets / sizeof targets[0]; ++i) {
        if (strcmp(name, targets[i].name) == 0) return &targets[i];
    }
    PyErr_SetString(PyExc_ValueError, "unknown link target type");
    return NULL;
}

static PyObject *
Context_add_card_link(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *type;
    long long timestamp = 0;
    int if_absent = 0;
    holder_new_link link = {0};
    static char *keywords[] = {
        "project_id", "card_id", "target_type", "target_id",
        "target_project_id", "kind", "label", "created_at", "if_absent", NULL
    };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ssss|$sszLp:add_card_link", keywords,
        &project_id, &card_id, &type, &link.target_id, &link.target_project_id,
        &link.kind, &link.label, &timestamp, &if_absent) || !ensure_context_open(self)) return NULL;

    const link_target_type *target_type = parse_link_target_type(type);
    if (target_type == NULL) return NULL;
    link.target_type = target_type->add;
    const int64_t created_at = timestamp;
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "created_at") != NULL) {
        link.created_at = &created_at;
    }
    const bool absent_only = if_absent != 0;
    if (if_absent) link.if_absent = &absent_only;
    return add_card_link(self, project_id, card_id, &link, true);
}

static PyObject *
Context_remove_card_link(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id, *card_id, *type, *target_id;
    const char *kind = NULL, *target_project_id = NULL;
    static char *keywords[] = {"project_id", "card_id", "target_type", "target_id", "kind", "target_project_id", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ssss|$sz:remove_card_link", keywords,
        &project_id, &card_id, &type, &target_id, &kind, &target_project_id) ||
        !ensure_context_open(self)) return NULL;
    const link_target_type *target_type = parse_link_target_type(type);
    if (target_type == NULL) return NULL;
    return remove_card_link(self, project_id, card_id, target_type->remove,
        target_id, kind, target_project_id, true);
}

static PyObject *
Context_list_cards(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    static char *keywords[] = {"project_id", NULL};

    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s:list_cards", keywords, &project_id)) {
        return NULL;
    }
    if (!ensure_context_open(self)) {
        return NULL;
    }

    PyObject *records = PyList_New(0);
    if (records == NULL) return NULL;
    PyObject *cursor = NULL;
    for (;;) {
        holder_arena *arena = holder_arena_new();
        if (arena == NULL) {
            Py_XDECREF(cursor);
            Py_DECREF(records);
            return PyErr_NoMemory();
        }
        holder_list_cards_parent parent = {0};
        const holder_card_list_item_page *page = NULL;
        holder_error *error = NULL;
        const int result = holder_list_cards(self->context, project_id, parent, NULL,
            HOLDER_LIST_CARDS_ORDER_DEFAULT, NULL,
            cursor == NULL ? NULL : PyBytes_AsString(cursor), false, false,
            HOLDER_LIST_CARDS_CARD_TYPE_NONE, arena, &page, &error);
        if (result == HOLDER_ERROR_NOT_FOUND) {
            holder_error_destroy(error);
            holder_arena_free(arena);
            Py_XDECREF(cursor);
            return records;
        }
        if (result != HOLDER_OK) {
            raise_holder_error(self, result, error);
            holder_arena_free(arena);
            Py_XDECREF(cursor);
            Py_DECREF(records);
            return NULL;
        }
        holder_error_destroy(error);
        for (size_t i = 0; i < page->items.count; ++i) {
            const holder_card_list_item *card = &page->items.items[i];
            PyObject *record = card_record(card->card_id, card->project_id,
                card->title, card->rel_path, card->parent_card_id, card->sort_key,
                card->created_at, card->updated_at, card->deleted_at, card->card_type, NULL);
            if (record == NULL || PyList_Append(records, record) < 0) {
                Py_XDECREF(record);
                holder_arena_free(arena);
                Py_XDECREF(cursor);
                Py_DECREF(records);
                return NULL;
            }
            Py_DECREF(record);
        }
        PyObject *next_cursor = page->next_cursor == NULL ? NULL : PyBytes_FromString(page->next_cursor);
        holder_arena_free(arena);
        Py_XDECREF(cursor);
        if (next_cursor == NULL) {
            if (PyErr_Occurred()) {
                Py_DECREF(records);
                return NULL;
            }
            return records;
        }
        cursor = next_cursor;
    }
}

static PyObject *
Context_list_cards_page(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *parent_card_id = NULL;
    int roots = 0;
    const char *tag = NULL;
    const char *order = "card_id";
    int limit = 256;
    const char *cursor = NULL;
    int include_content = 0;
    int include_child_count = 0;
    const char *card_type = NULL;
    static char *keywords[] = {
        "project_id", "parent_card_id", "roots", "tag", "order", "limit", "cursor", "include_content",
        "include_child_count", "card_type", NULL
    };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "s|$zpzsizppz:list_cards_page", keywords, &project_id,
                                    &parent_card_id, &roots, &tag, &order, &limit, &cursor, &include_content,
                                    &include_child_count, &card_type) ||
        !ensure_context_open(self)) {
        return NULL;
    }
    holder_list_cards_parent parent = {0};
    if (parent_card_id != NULL) {
        parent.kind = HOLDER_LIST_CARDS_PARENT_CARD_ID;
        parent.card_id = parent_card_id;
    } else if (roots) {
        parent.kind = HOLDER_LIST_CARDS_PARENT_ROOTS;
    }
    holder_list_cards_order card_order;
    if (strcmp(order, "card_id") == 0) {
        card_order = HOLDER_LIST_CARDS_ORDER_CARD_ID_ASC;
    } else if (strcmp(order, "updated") == 0) {
        card_order = HOLDER_LIST_CARDS_ORDER_UPDATED_DESC;
    } else if (strcmp(order, "sort_key") == 0) {
        card_order = HOLDER_LIST_CARDS_ORDER_SORT_KEY_ASC;
    } else if (strcmp(order, "created") == 0) {
        card_order = HOLDER_LIST_CARDS_ORDER_CREATED_DESC;
    } else if (strcmp(order, "title") == 0) {
        card_order = HOLDER_LIST_CARDS_ORDER_TITLE_ASC;
    } else {
        PyErr_SetString(PyExc_ValueError, "order must be 'card_id', 'updated', 'sort_key', 'created' or 'title'");
        return NULL;
    }
    holder_list_cards_card_type type = HOLDER_LIST_CARDS_CARD_TYPE_NONE;
    if (card_type != NULL) {
        if (strcmp(card_type, "any") == 0) {
            type = HOLDER_LIST_CARDS_CARD_TYPE_ANY;
        } else if (strcmp(card_type, "ai") == 0) {
            type = HOLDER_LIST_CARDS_CARD_TYPE_AI;
        } else if (strcmp(card_type, "thread") == 0) {
            type = HOLDER_LIST_CARDS_CARD_TYPE_THREAD;
        } else if (strcmp(card_type, "script") == 0) {
            type = HOLDER_LIST_CARDS_CARD_TYPE_SCRIPT;
        } else {
            PyErr_SetString(PyExc_ValueError, "card_type must be 'any', 'ai', 'thread' or 'script'");
            return NULL;
        }
    }
    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card_list_item_page *page = NULL;
    holder_error *error = NULL;
    const int32_t requested_limit = limit;
    const int result = holder_list_cards(self->context, project_id, parent, tag, card_order, &requested_limit,
        cursor, include_content != 0, include_child_count != 0, type, arena, &page, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *cards = PyList_New(0);
    if (cards == NULL) {
        holder_arena_free(arena);
        return NULL;
    }
    for (size_t i = 0; i < page->items.count; ++i) {
        const holder_card_list_item *card = &page->items.items[i];
        PyObject *record = card_record(card->card_id, card->project_id, card->title,
            card->rel_path, card->parent_card_id, card->sort_key, card->created_at,
            card->updated_at, card->deleted_at, card->card_type, include_content ? card->content : NULL);
        if (record == NULL ||
            (card->child_count != NULL && put_int64(record, "child_count", *card->child_count) < 0) ||
            (card->revision != NULL && put_text(record, "revision", card->revision) < 0) ||
            (card->prompted != NULL && put_prompt(record, card->prompted) < 0) ||
            PyList_Append(cards, record) < 0) {
            Py_XDECREF(record);
            Py_DECREF(cards);
            holder_arena_free(arena);
            return NULL;
        }
        Py_DECREF(record);
    }
    PyObject *next_cursor = page->next_cursor == NULL
        ? Py_NewRef(Py_None) : PyUnicode_FromString(page->next_cursor);
    holder_arena_free(arena);
    if (next_cursor == NULL) {
        Py_DECREF(cards);
        return NULL;
    }
    PyObject *response = Py_BuildValue("{s:O,s:O}", "cards", cards, "next_cursor", next_cursor);
    Py_DECREF(cards);
    Py_DECREF(next_cursor);
    return response;
}

static PyObject *
Context_get_card_content(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id = NULL;
    const char *card_id = NULL;
    static char *keywords[] = {"project_id", "card_id", NULL};

    if (!PyArg_ParseTupleAndKeywords(
            args,
            kwargs,
            "ss:get_card_content",
            keywords,
            &project_id,
            &card_id)) {
        return NULL;
    }
    if (!ensure_context_open(self)) {
        return NULL;
    }

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_get_card(self->context, project_id, card_id,
                                       arena, &card, &error);
    if (result != HOLDER_OK) {
        raise_holder_error(self, result, error);
        holder_arena_free(arena);
        return NULL;
    }
    holder_error_destroy(error);
    PyObject *content = PyUnicode_FromString(card->content);
    holder_arena_free(arena);
    return content;
}

static PyObject *
Context_get_live_card(ContextObject *self, PyObject *args)
{
    const char *project_id;
    const char *card_id;
    if (!PyArg_ParseTuple(args, "ss:get_live_card", &project_id, &card_id) ||
        !ensure_context_open(self)) return NULL;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_get_card(self->context, project_id, card_id, arena, &card, &error);
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = full_card_record(card);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_patch_card(ContextObject *self, PyObject *args, PyObject *kwargs)
{
    const char *project_id;
    const char *card_id;
    holder_card_update update = {0};
    const char *parent = NULL;
    double sort_key = 0;
    long long timestamp = 0;
    int overwrite_flag = 0;
    static char *keywords[] = {
        "project_id", "card_id", "title", "content", "parent_card_id", "sort_key", "updated_at",
        "base_revision", "overwrite", NULL
    };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|$sszdLsp:patch_card", keywords,
        &project_id, &card_id, &update.title, &update.content, &parent, &sort_key, &timestamp,
        &update.base_revision, &overwrite_flag) ||
        !ensure_context_open(self)) return NULL;

    if (kwargs != NULL && PyDict_GetItemString(kwargs, "parent_card_id") != NULL) {
        update.parent_card_id.change = parent == NULL ? HOLDER_CLEAR : HOLDER_SET;
        update.parent_card_id.value = parent;
    }
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "sort_key") != NULL) {
        update.sort_key = &sort_key;
    }
    const int64_t updated_at = timestamp;
    if (kwargs != NULL && PyDict_GetItemString(kwargs, "updated_at") != NULL) {
        update.updated_at = &updated_at;
    }

    const bool overwrite = overwrite_flag != 0;
    update.overwrite = &overwrite;

    holder_arena *arena = holder_arena_new();
    if (arena == NULL) return PyErr_NoMemory();
    const holder_card *card = NULL;
    holder_error *error = NULL;
    const int result = holder_update_card(self->context, project_id, card_id, &update,
        arena, &card, &error);
    PyObject *record = NULL;
    if (result == HOLDER_OK) {
        holder_error_destroy(error);
        record = full_card_record(card);
    } else {
        raise_holder_error(self, result, error);
    }
    holder_arena_free(arena);
    return record;
}

static PyObject *
Context_get_closed(ContextObject *self, void *Py_UNUSED(closure))
{
    return PyBool_FromLong(self->context == NULL);
}

PyDoc_STRVAR(
    Context_doc,
    "Context(data_dir, schema_sql)\n--\n\n"
    "Own an embedded libholder context. Use holder.open_workspace in public code."
);

static PyMethodDef Context_methods[] = {
    {"import_project", PyCFunction_CAST(Context_import_project), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Import a durable plain project into an empty context database.")},
    {"list_milestones", PyCFunction_CAST(Context_list_milestones), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("List a card's milestones.")},
    {"add_milestone", PyCFunction_CAST(Context_add_milestone), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Add a milestone with labelled dates and return it.")},
    {"update_milestone", PyCFunction_CAST(Context_update_milestone), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Partially update a milestone: absent keeps a field, None clears it.")},
    {"remove_milestone", PyCFunction_CAST(Context_remove_milestone), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Remove a milestone and return the card's remaining milestones.")},
    {"get_identity_briefing", PyCFunction_CAST(Context_get_identity_briefing), METH_VARARGS | METH_KEYWORDS,
     "Get a person's recent sources, meetings and open commitments."},
    {"list_identity_milestones", PyCFunction_CAST(Context_list_identity_milestones), METH_VARARGS | METH_KEYWORDS,
     "List a person's milestones on live cards in a project."},
    {"list_milestones_by_day", PyCFunction_CAST(Context_list_milestones_by_day), METH_VARARGS | METH_KEYWORDS,
     "List project milestones by an inclusive range of calendar days."},
    {"list_milestones_by_instant", PyCFunction_CAST(Context_list_milestones_by_instant), METH_VARARGS | METH_KEYWORDS,
     "List project milestones by an inclusive range of Unix timestamps."},
    {"get_calendar", PyCFunction_CAST(Context_get_calendar), METH_VARARGS | METH_KEYWORDS,
     "Read project milestones and card changes over a date window."},
    {"calendar_milestones", PyCFunction_CAST(Context_calendar_milestones), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("List a project's live milestones with a date in days in a time zone.")},
    {"list_tags", PyCFunction_CAST(Context_list_tags), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("List a card's normalized tags.")},
    {"list_editable_tags", PyCFunction_CAST(Context_list_editable_tags), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("List tags on a card's editable trailing tag line.")},
    {"list_project_tags", PyCFunction_CAST(Context_list_project_tags), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("List project tags and live-card counts.")},
    {"cards_with_tag", PyCFunction_CAST(Context_cards_with_tag), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Find live cards carrying a tag in a project.")},
    {"add_tag", PyCFunction_CAST(Context_add_tag), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Semantically add a tag and return core's status.")},
    {"remove_tag", PyCFunction_CAST(Context_remove_tag), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Remove a trailing tag and return core's status.")},
    {"list_links", PyCFunction_CAST(Context_list_links),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Read a card's connections and hierarchy.")},
    {"add_link", PyCFunction_CAST(Context_add_link),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Add or update an explicit card connection.")},
    {"remove_link", PyCFunction_CAST(Context_remove_link),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Remove an explicit card connection.")},
    {"close", (PyCFunction)Context_close, METH_NOARGS,
     PyDoc_STR("Release the native Holder context. Safe to call repeatedly.")},
    {"__enter__", (PyCFunction)Context_enter, METH_NOARGS, NULL},
    {"__exit__", (PyCFunction)Context_exit, METH_VARARGS, NULL},
    {"create_project", PyCFunction_CAST(Context_create_project),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Create a plain Holder project.")},
    {"restore_recovery_snapshot", PyCFunction_CAST(Context_restore_recovery_snapshot),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Restore recovery snapshot lines into a new plain project.")},
    {"restore_recovery_bundle", PyCFunction_CAST(Context_restore_recovery_bundle),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Restore recovery lines with local asset files.")},
    {"restore_recovery_snapshot_file", PyCFunction_CAST(Context_restore_recovery_snapshot_file),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Restore a recovery snapshot file into a new plain project.")},
    {"list_projects", PyCFunction_CAST(Context_list_projects), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("List Holder projects.")},
    {"get_project", PyCFunction_CAST(Context_get_project),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Get one project by exact ID.")},
    {"update_project", PyCFunction_CAST(Context_update_project),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Update a project's saved settings.")},
    {"list_resources", PyCFunction_CAST(Context_list_resources),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("List a project's resources.")},
    {"get_resource", PyCFunction_CAST(Context_get_resource),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Read a resource by project and resource ID.")},
    {"create_resource", PyCFunction_CAST(Context_create_resource),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Create a project resource.")},
    {"update_resource", PyCFunction_CAST(Context_update_resource),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Update a project resource.")},
    {"delete_resource", PyCFunction_CAST(Context_delete_resource),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Delete a resource and its links.")},
    {"list_resource_backlinks", PyCFunction_CAST(Context_list_resource_backlinks),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("List links to a resource.")},
    {"list_card_resources", PyCFunction_CAST(Context_list_card_resources),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("List a card's attached resources.")},
    {"attach_card_resource", PyCFunction_CAST(Context_attach_card_resource),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Attach a resource and list current attachments.")},
    {"detach_card_resource", PyCFunction_CAST(Context_detach_card_resource),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Detach a resource and list remaining attachments.")},
    {"retrieve_asset_file", PyCFunction_CAST(Context_retrieve_asset_file),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Verify and write an asset to a local file.")},
    {"import_asset_file", PyCFunction_CAST(Context_import_asset_file),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Import a local file and attach it to a card.")},
    {"list_storage_locations", PyCFunction_CAST(Context_list_storage_locations),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("List a project's storage locations.")},
    {"get_storage_location", PyCFunction_CAST(Context_get_storage_location),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Read a storage location.")},
    {"create_local_storage_location", PyCFunction_CAST(Context_create_local_storage_location),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Create a local storage location.")},
    {"rename_storage_location", PyCFunction_CAST(Context_rename_storage_location),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Rename a storage location.")},
    {"delete_storage_location", PyCFunction_CAST(Context_delete_storage_location),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Delete an unused storage location.")},
    {"create_card", PyCFunction_CAST(Context_create_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Create a card and return its metadata.")},
    {"list_cards", PyCFunction_CAST(Context_list_cards),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("List live cards in a project.")},
    {"get_card", PyCFunction_CAST(Context_get_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Get one card by exact ID and scope.")},
    {"resolve_card", PyCFunction_CAST(Context_resolve_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Resolve a live or trashed card through Core.")},
    {"move_card", PyCFunction_CAST(Context_move_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Move a card using Core's placement rules.")},
    {"list_trashed_cards", PyCFunction_CAST(Context_list_trashed_cards),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("List trashed card metadata in a project.")},
    {"trash_card", PyCFunction_CAST(Context_trash_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Move a card to Trash and promote its live children.")},
    {"restore_card", PyCFunction_CAST(Context_restore_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Restore one trashed card through Core.")},
    {"delete_trash_item", PyCFunction_CAST(Context_delete_trash_item),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Permanently remove a trashed item from its project.")},
    {"purge_card", PyCFunction_CAST(Context_purge_card),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Permanently remove a card that is already in Trash.")},
    {"list_cards_page", PyCFunction_CAST(Context_list_cards_page), METH_VARARGS | METH_KEYWORDS,
     PyDoc_STR("Return one page of a project's live cards, by parent, tag and order.")},
    {"add_card_link", PyCFunction_CAST(Context_add_card_link), METH_VARARGS | METH_KEYWORDS,
     "Create a qualified link and return its record."},
    {"remove_card_link", PyCFunction_CAST(Context_remove_card_link), METH_VARARGS | METH_KEYWORDS,
     "Remove a qualified link and return the remaining visible links."},
    {"list_link_kinds", PyCFunction_CAST(Context_list_link_kinds), METH_NOARGS,
     "List the known link kinds with their labels."},
    {"list_card_backlinks", PyCFunction_CAST(Context_list_card_backlinks), METH_VARARGS | METH_KEYWORDS,
     "List the links to a live card."},
    {"search_cards", PyCFunction_CAST(Context_search_cards), METH_VARARGS | METH_KEYWORDS,
     "Search live cards in a project by relevance."},
    {"search_pdf_pages", PyCFunction_CAST(Context_search_pdf_pages), METH_VARARGS | METH_KEYWORDS,
     "Search saved PDF pages in a project."},
    {"search_resources", PyCFunction_CAST(Context_search_resources), METH_VARARGS | METH_KEYWORDS,
     "Search resource metadata in a project by relevance."},
    {"resolve_card_reference", PyCFunction_CAST(Context_resolve_card_reference), METH_VARARGS | METH_KEYWORDS,
     "Resolve a card reference within a project and deletion scope."},
    {"get_card_metadata", PyCFunction_CAST(Context_get_card_metadata), METH_VARARGS | METH_KEYWORDS,
     "Read live card metadata without loading the card body."},
    {"get_card_breadcrumbs", PyCFunction_CAST(Context_get_card_breadcrumbs), METH_VARARGS | METH_KEYWORDS,
     "Read the project-to-card path of a live card."},
    {"list_card_history", PyCFunction_CAST(Context_list_card_history), METH_VARARGS | METH_KEYWORDS,
     "List saved card history in pages."},
    {"list_project_history", PyCFunction_CAST(Context_list_project_history), METH_VARARGS | METH_KEYWORDS,
     "List saved project activity in pages."},
    {"list_resource_history", PyCFunction_CAST(Context_list_resource_history), METH_VARARGS | METH_KEYWORDS,
     "List saved resource metadata revisions in pages."},
    {"get_resource_history_snapshot", PyCFunction_CAST(Context_get_resource_history_snapshot),
     METH_VARARGS | METH_KEYWORDS, "Read saved resource metadata at a revision."},
    {"restore_resource_history_snapshot", PyCFunction_CAST(Context_restore_resource_history_snapshot),
     METH_VARARGS | METH_KEYWORDS, "Restore saved resource metadata as a new commit."},
    {"get_card_history_snapshot", PyCFunction_CAST(Context_get_card_history_snapshot),
     METH_VARARGS | METH_KEYWORDS, "Read a saved card snapshot."},
    {"compare_card_history", PyCFunction_CAST(Context_compare_card_history),
     METH_VARARGS | METH_KEYWORDS, "Compare two saved card snapshots or the change in one commit."},
    {"restore_card_history_snapshot", PyCFunction_CAST(Context_restore_card_history_snapshot),
     METH_VARARGS | METH_KEYWORDS, "Restore a saved card snapshot as a new commit."},
    {"get_live_card", PyCFunction_CAST(Context_get_live_card), METH_VARARGS,
     "Read a live card with content and tags."},
    {"add_card_tag", PyCFunction_CAST(Context_add_card_tag), METH_VARARGS | METH_KEYWORDS,
     "Add a tag and return the card's complete record."},
    {"remove_card_tag", PyCFunction_CAST(Context_remove_card_tag), METH_VARARGS | METH_KEYWORDS,
     "Remove a tag and return the card's complete record."},
    {"list_project_tag_counts", PyCFunction_CAST(Context_list_project_tag_counts), METH_VARARGS | METH_KEYWORDS,
     "List project tag counts, raising if the project is missing."},
    {"list_trash", PyCFunction_CAST(Context_list_trash), METH_VARARGS | METH_KEYWORDS,
     "List the detached Trash records for a project."},
    {"empty_trash", PyCFunction_CAST(Context_empty_trash), METH_VARARGS,
     "Permanently clear matching items from the project's Trash."},
    {"move_card_record", PyCFunction_CAST(Context_move_card_record), METH_VARARGS | METH_KEYWORDS,
     "Move a card and return its complete record."},
    {"trash_card_record", PyCFunction_CAST(Context_trash_card_record), METH_VARARGS | METH_KEYWORDS,
     "Trash a card and return its complete record."},
    {"restore_card_record", PyCFunction_CAST(Context_restore_card_record), METH_VARARGS | METH_KEYWORDS,
     "Restore a card and return its complete record."},
    {"create_card_record", PyCFunction_CAST(Context_create_card_record), METH_VARARGS | METH_KEYWORDS,
     "Create a card and return its complete record."},
    {"patch_card", PyCFunction_CAST(Context_patch_card), METH_VARARGS | METH_KEYWORDS,
     "Update only the supplied fields of a live card."},
    {"get_card_content", PyCFunction_CAST(Context_get_card_content),
     METH_VARARGS | METH_KEYWORDS, PyDoc_STR("Return a card's Markdown body.")},
    {NULL, NULL, 0, NULL}
};

static PyGetSetDef Context_getset[] = {
    {"closed", (getter)Context_get_closed, NULL,
     PyDoc_STR("Whether the native context has been released."), NULL},
    {NULL, NULL, NULL, NULL, NULL}
};

static PyType_Slot Context_slots[] = {
    {Py_tp_doc, (void *)Context_doc},
    {Py_tp_dealloc, (void *)Context_dealloc},
    {Py_tp_init, (void *)Context_init},
    {Py_tp_new, (void *)PyType_GenericNew},
    {Py_tp_methods, Context_methods},
    {Py_tp_getset, Context_getset},
    {0, NULL}
};

static const PyType_Spec Context_spec = {
    .name = "holder._embedded._native.Context",
    .basicsize = sizeof(ContextObject),
    .itemsize = 0,
    .flags = Py_TPFLAGS_DEFAULT,
    .slots = Context_slots,
};

static int
holder_module_traverse(PyObject *module, visitproc visit, void *arg)
{
    holder_module_state *state = PyModule_GetState(module);
    Py_VISIT(state->holder_error);
    return 0;
}

static int
holder_module_clear(PyObject *module)
{
    holder_module_state *state = PyModule_GetState(module);
    Py_CLEAR(state->holder_error);
    return 0;
}

static int
holder_module_exec(PyObject *module)
{
    if (PyModule_AddIntConstant(module, "CARD_PAGE_MAX_LIMIT", 1000) < 0 ||
        PyModule_AddIntConstant(module, "WORKSPACE_BRIDGE_VERSION", 1) < 0) {
        return -1;
    }
    holder_module_state *state = PyModule_GetState(module);
    state->holder_error = PyErr_NewException(
        "holder._embedded._native.HolderError",
        PyExc_RuntimeError,
        NULL
    );
    if (state->holder_error == NULL) {
        return -1;
    }
    if (PyModule_AddObjectRef(module, "HolderError", state->holder_error) < 0) {
        return -1;
    }

    PyType_Spec context_spec = Context_spec;
    PyObject *context_type = PyType_FromModuleAndSpec(module, &context_spec, NULL);
    if (context_type == NULL) {
        return -1;
    }
    if (PyModule_AddObject(module, "Context", context_type) < 0) {
        Py_DECREF(context_type);
        return -1;
    }
    return 0;
}

static PyModuleDef_Slot holder_module_slots[] = {
    {Py_mod_exec, holder_module_exec},
    {0, NULL}
};

static struct PyModuleDef holder_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "_native",
    .m_doc = "Native CPython bindings for embedded libholder.",
    .m_size = sizeof(holder_module_state),
    .m_methods = NULL,
    .m_slots = holder_module_slots,
    .m_traverse = holder_module_traverse,
    .m_clear = holder_module_clear,
    .m_free = NULL,
};

PyMODINIT_FUNC
PyInit__native(void)
{
    return PyModuleDef_Init(&holder_module);
}
