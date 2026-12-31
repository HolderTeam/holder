// Lets a second Holder ask the one that's open to show its window, through a named Windows event.
//
// GApplication does this over D-Bus, but on Windows that needs gdbus.exe: a bus that every GLib program
// of the session would then share with Holder.

#include <glib.h>
#include <windows.h>

typedef void (*ShowFunc) (gpointer data);

typedef struct {
  GSource source;
  GPollFD poll;
} ShowSource;

static HANDLE show_event = NULL;

// Returns TRUE if a Holder with this application ID is open. It has then been asked to show its window.
// Otherwise, this Holder is the one that others will ask, until holder_windows_stop_listening.
gboolean
holder_windows_ask_open_holder (const gchar *application_id)
{
  gchar *name = g_strconcat ("Local\\", application_id, ".show", NULL);
  gunichar2 *wide_name = g_utf8_to_utf16 (name, -1, NULL, NULL, NULL);
  gboolean asked = FALSE;

  // Without a name or an event, Holder just opens.
  if (wide_name != NULL)
    show_event = CreateEventW (NULL, TRUE, FALSE, (LPCWSTR) wide_name);
  if (show_event != NULL && GetLastError () == ERROR_ALREADY_EXISTS)
    {
      // Windows only lets the program that the person just started come to the front. Pass that on.
      AllowSetForegroundWindow (ASFW_ANY);
      asked = SetEvent (show_event);
      CloseHandle (show_event);
      show_event = NULL;
    }
  g_free (wide_name);
  g_free (name);
  return asked;
}

static gboolean
show_source_check (GSource *source)
{
  return (((ShowSource *) source)->poll.revents & G_IO_IN) != 0;
}

static gboolean
show_source_dispatch (GSource *source, GSourceFunc callback, gpointer data)
{
  (void) source;
  ResetEvent (show_event);
  if (callback != NULL)
    ((ShowFunc) (void (*) (void)) callback) (data);
  return G_SOURCE_CONTINUE;
}

static GSourceFuncs show_source_funcs = {
  .check = show_source_check,
  .dispatch = show_source_dispatch,
};

static GSource *show_source = NULL;

void
holder_windows_listen (ShowFunc show, gpointer data)
{
  ShowSource *source;

  if (show_event == NULL || show_source != NULL)
    return;
  show_source = g_source_new (&show_source_funcs, sizeof (ShowSource));
  source = (ShowSource *) show_source;
  source->poll.fd = (gintptr) show_event;
  source->poll.events = G_IO_IN;
  g_source_add_poll (show_source, &source->poll);
  g_source_set_callback (show_source, (GSourceFunc) (void (*) (void)) show, data, NULL);
  g_source_attach (show_source, NULL);
}

// From here on, starting Holder opens a new one instead of asking this one, which is closing.
void
holder_windows_stop_listening (void)
{
  if (show_source != NULL)
    {
      g_source_destroy (show_source);
      g_source_unref (show_source);
      show_source = NULL;
    }
  if (show_event != NULL)
    {
      CloseHandle (show_event);
      show_event = NULL;
    }
}
