/*
 * doompad: pairs Bluetooth game pads and keyboards (BlueZ over D-Bus), for
 * the DOOM app in ReToon. Commands on stdin, one a line; after every change
 * one line of JSON on stdout (doom.sh connects both to the Toon's broker).
 *
 *   scan            look for devices, a minute and a half at most
 *   pair ADDRESS    pair, trust and connect one that was found
 *   forget ADDRESS  remove a pairing
 *   stop            stop looking
 *
 * It answers the pairing questions of the one device being paired, and only
 * while it is being paired.
 */
#include <gio/gio.h>
#include <stdio.h>
#include <string.h>

#define BLUEZ "org.bluez"
#define ADAPTER "org.bluez.Adapter1"
#define DEVICE "org.bluez.Device1"
#define AGENT_PATH "/doompad/agent"
#define SCAN_SECONDS 90

static GMainLoop *loop;
static GDBusConnection *bus;
static char adapter[128], target[128];	/* target: the device being paired */
static char message[200];
static const char *state = "idle";	/* idle, scan, pairing, done, error */
static gint64 scan_end;		/* looking until then, 0 = not */
static gboolean scanning;	/* BlueZ is really looking */
static guint later;		/* what waits for the proxy to pause */
static GString *shown;

/* ReToon's Bluetooth proxy listens all the time, and then BlueZ can not look
 * for or connect LE devices. It pauses while this file is fresh (2 minutes). */
static const char *pause_file = "/run/toon/bt-pause";
static gint64 pause_time;	/* last touch, 0 = not paused by us */

static gboolean radio(gboolean want)	/* TRUE: it was not paused yet, wait a second */
{
	gboolean fresh = want && !pause_time;

	if (want) {
		if (!g_file_set_contents(pause_file, "", 0, NULL))
			fprintf(stderr, "doompad: cannot write %s\n", pause_file);
		pause_time = g_get_monotonic_time();
	} else if (pause_time) {
		remove(pause_file);
		pause_time = 0;
	}
	return fresh;
}

static void show(void);
static void set(const char *s, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void set(const char *s, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	g_vsnprintf(message, sizeof(message), fmt, ap);
	va_end(ap);
	state = s;
}

static GVariant *call(const char *path, const char *iface, const char *method, GVariant *args, GError **err)
{
	return g_dbus_connection_call_sync(bus, BLUEZ, path, iface, method, args, NULL,
					   G_DBUS_CALL_FLAGS_NONE, 5000, NULL, err);
}

static gboolean run(const char *path, const char *iface, const char *method, GVariant *args)
{
	GError *err = NULL;
	GVariant *r = call(path, iface, method, args, &err);

	if (!r) {
		fprintf(stderr, "doompad: %s: %s\n", method, err->message);
		g_error_free(err);
		return FALSE;
	}
	g_variant_unref(r);
	return TRUE;
}

/* 1 game pad, 2 keyboard, 0 something else */
static int kind_of(const char *icon, guint32 cls, guint16 appearance)
{
	int major = (cls >> 8) & 0x1f, minor = (cls >> 2) & 0x3f;

	if (!g_strcmp0(icon, "input-gaming") || appearance == 0x03c3 || appearance == 0x03c4 ||
	    (major == 5 && ((minor & 0x0f) == 1 || (minor & 0x0f) == 2)))
		return 1;
	if (!g_strcmp0(icon, "input-keyboard") || appearance == 0x03c1 || (major == 5 && (minor & 0x10)))
		return 2;
	return 0;
}

static void json(GString *o, const char *s)
{
	g_string_append_c(o, '"');
	for (; *s; s++) {
		if (*s == '"' || *s == '\\')
			g_string_append_c(o, '\\');
		if ((unsigned char)*s >= 0x20)
			g_string_append_c(o, *s);
	}
	g_string_append_c(o, '"');
}

/* Read what BlueZ knows; print it when it is different from the last time. */
static void show(void)
{
	GString *o = g_string_new(NULL);
	GVariantIter *objs, *ifaces;
	const char *path, *iface, *sep = "";
	GVariant *r = call("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", NULL, NULL), *p;

	adapter[0] = 0;
	g_string_append(o, ",\"devices\":[");
	if (r && g_variant_is_of_type(r, G_VARIANT_TYPE("(a{oa{sa{sv}}})"))) {
		g_variant_get(r, "(a{oa{sa{sv}}})", &objs);
		while (g_variant_iter_next(objs, "{&oa{sa{sv}}}", &path, &ifaces)) {
			while (g_variant_iter_next(ifaces, "{&s@a{sv}}", &iface, &p)) {
				const char *addr = "", *name = NULL, *icon = NULL;
				gboolean paired = FALSE, connected = FALSE;
				guint32 cls = 0;
				guint16 app = 0;
				int kind;

				if (!strcmp(iface, ADAPTER) && !adapter[0])
					g_strlcpy(adapter, path, sizeof(adapter));
				if (strcmp(iface, DEVICE)) {
					g_variant_unref(p);
					continue;
				}
				g_variant_lookup(p, "Address", "&s", &addr);
				g_variant_lookup(p, "Name", "&s", &name);
				g_variant_lookup(p, "Icon", "&s", &icon);
				g_variant_lookup(p, "Class", "u", &cls);
				g_variant_lookup(p, "Appearance", "q", &app);
				g_variant_lookup(p, "Paired", "b", &paired);
				g_variant_lookup(p, "Connected", "b", &connected);
				kind = kind_of(icon, cls, app);
				if (kind) {
					g_string_append_printf(o, "%s{\"id\":", sep);
					json(o, addr);
					g_string_append(o, ",\"name\":");
					json(o, name && *name ? name : addr);
					g_string_append_printf(o, ",\"kind\":\"%s\",\"paired\":%s,\"connected\":%s}",
						kind == 1 ? "pad" : "keyboard", paired ? "true" : "false",
						connected ? "true" : "false");
					sep = ",";
				}
				g_variant_unref(p);
			}
			g_variant_iter_free(ifaces);
		}
		g_variant_iter_free(objs);
	}
	if (r)
		g_variant_unref(r);
	g_string_append(o, "]}");
	if (!adapter[0])
		set("error", "Bluetooth is not running.");
	else if (!strcmp(message, "Bluetooth is not running."))
		set("idle", "%s", "");

	GString *all = g_string_new("{\"state\":");
	json(all, state);
	g_string_append(all, ",\"message\":");
	json(all, message);
	g_string_append(all, o->str);
	g_string_free(o, TRUE);
	if (!g_string_equal(all, shown)) {
		puts(all->str);
		fflush(stdout);
	}
	g_string_free(shown, TRUE);
	shown = all;
}

/* The object path of an address BlueZ knows; FALSE when it does not. */
static gboolean path_of(const char *addr, char *path, size_t len)
{
	GError *err = NULL;
	GVariant *r;
	char *dev;

	if (!adapter[0] || strlen(addr) != 17 || strspn(addr, "0123456789ABCDEF:") != 17)
		return FALSE;
	dev = g_strdelimit(g_strdup(addr), ":", '_');
	g_snprintf(path, len, "%s/dev_%s", adapter, dev);
	g_free(dev);
	r = call(path, "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", DEVICE, "Address"), &err);
	g_clear_error(&err);
	if (!r)
		return FALSE;
	g_variant_unref(r);
	return TRUE;
}

static void scan_stop(void)
{
	if (later)
		g_source_remove(later);
	later = 0;
	if (scanning)
		run(adapter, ADAPTER, "StopDiscovery", NULL);
	scanning = FALSE;
	scan_end = 0;
}

static gboolean scan_start(gpointer data)
{
	GVariantBuilder f;

	(void)data;
	later = 0;
	run(adapter, "org.freedesktop.DBus.Properties", "Set",
	    g_variant_new("(ssv)", ADAPTER, "Powered", g_variant_new_boolean(TRUE)));
	g_variant_builder_init(&f, G_VARIANT_TYPE("a{sv}"));
	g_variant_builder_add(&f, "{sv}", "Transport", g_variant_new_string("auto"));
	run(adapter, ADAPTER, "SetDiscoveryFilter", g_variant_new("(a{sv})", &f));
	scanning = run(adapter, ADAPTER, "StartDiscovery", NULL);
	if (!scanning) {
		scan_end = 0;
		radio(FALSE);
		set("error", "Bluetooth could not start looking.");
		show();
	}
	return FALSE;
}

/* ---------- the pairing agent ---------- */
static const char agent_xml[] =
	"<node><interface name='org.bluez.Agent1'>"
	"<method name='Release'/><method name='Cancel'/>"
	"<method name='RequestPinCode'><arg type='o' direction='in'/><arg type='s' direction='out'/></method>"
	"<method name='DisplayPinCode'><arg type='o' direction='in'/><arg type='s' direction='in'/></method>"
	"<method name='RequestPasskey'><arg type='o' direction='in'/><arg type='u' direction='out'/></method>"
	"<method name='DisplayPasskey'><arg type='o' direction='in'/><arg type='u' direction='in'/><arg type='q' direction='in'/></method>"
	"<method name='RequestConfirmation'><arg type='o' direction='in'/><arg type='u' direction='in'/></method>"
	"<method name='RequestAuthorization'><arg type='o' direction='in'/></method>"
	"<method name='AuthorizeService'><arg type='o' direction='in'/><arg type='s' direction='in'/></method>"
	"</interface></node>";

static void agent_call(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface,
		       const gchar *method, GVariant *args, GDBusMethodInvocation *inv, gpointer data)
{
	const char *dev = "", *pin;
	guint32 key;

	(void)c; (void)sender; (void)path; (void)iface; (void)data;
	if (g_variant_n_children(args) > 0)
		g_variant_get_child(args, 0, "&o", &dev);
	if (g_variant_n_children(args) > 0 && (!target[0] || strcmp(dev, target))) {
		g_dbus_method_invocation_return_dbus_error(inv, "org.bluez.Error.Rejected", "not this device");
		return;
	}
	if (!strcmp(method, "RequestPinCode")) {
		g_dbus_method_invocation_return_value(inv, g_variant_new("(s)", "0000"));
		return;
	}
	if (!strcmp(method, "RequestPasskey")) {
		g_dbus_method_invocation_return_value(inv, g_variant_new("(u)", 0));
		return;
	}
	if (!strcmp(method, "DisplayPinCode")) {
		g_variant_get_child(args, 1, "&s", &pin);
		set("pairing", "Type %s on the keyboard, then Enter.", pin);
	} else if (!strcmp(method, "DisplayPasskey")) {
		g_variant_get_child(args, 1, "u", &key);
		set("pairing", "Type %06u on the keyboard, then Enter.", key);
	}
	g_dbus_method_invocation_return_value(inv, NULL);
	show();
}

static const GDBusInterfaceVTable agent_vtable = { .method_call = agent_call };

static void agent(gboolean on)
{
	static gboolean registered;

	if (on == registered)
		return;
	if (on) {
		registered = run("/org/bluez", "org.bluez.AgentManager1", "RegisterAgent",
				 g_variant_new("(os)", AGENT_PATH, "DisplayYesNo"));
	} else {
		run("/org/bluez", "org.bluez.AgentManager1", "UnregisterAgent", g_variant_new("(o)", AGENT_PATH));
		registered = FALSE;
	}
}

/* ---------- pairing: Pair, Trusted, Connect ---------- */
static void finished(const char *s, const char *text)
{
	set(s, "%s", text);
	agent(FALSE);
	target[0] = 0;
	radio(FALSE);
	show();
}

static void connected(GObject *src, GAsyncResult *res, gpointer data)
{
	GVariant *r = g_dbus_connection_call_finish(bus, res, NULL), *v = NULL, *in;
	gboolean is = r != NULL;

	(void)src; (void)data;
	if (r)
		g_variant_unref(r);
	else	/* it may have connected by itself in the meantime */
		v = call(target, "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", DEVICE, "Connected"), NULL);
	if (v) {
		g_variant_get(v, "(v)", &in);
		is = g_variant_is_of_type(in, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(in);
		g_variant_unref(in);
		g_variant_unref(v);
	}
	if (is)
		finished("done", "Connected. Ready to play.");
	else
		finished("done", "Paired. Press a button on it to connect.");
}

static void paired(GObject *src, GAsyncResult *res, gpointer data)
{
	GError *err = NULL;
	GVariant *r = g_dbus_connection_call_finish(bus, res, &err);
	char *e = r ? NULL : g_dbus_error_get_remote_error(err);

	(void)src; (void)data;
	if (r)
		g_variant_unref(r);
	g_clear_error(&err);
	if (!r && g_strcmp0(e, "org.bluez.Error.AlreadyExists")) {
		g_free(e);
		finished("error", "Pairing did not work. Put it in pairing mode and try again.");
		return;
	}
	g_free(e);
	run(target, "org.freedesktop.DBus.Properties", "Set",
	    g_variant_new("(ssv)", DEVICE, "Trusted", g_variant_new_boolean(TRUE)));
	set("pairing", "Paired. Connecting...");
	show();
	g_dbus_connection_call(bus, BLUEZ, target, DEVICE, "Connect", NULL, NULL,
			       G_DBUS_CALL_FLAGS_NONE, 30000, NULL, connected, NULL);
}

static gboolean pair_start(gpointer data)
{
	(void)data;
	later = 0;
	agent(TRUE);
	g_dbus_connection_call(bus, BLUEZ, target, DEVICE, "Pair", NULL, NULL,
			       G_DBUS_CALL_FLAGS_NONE, 60000, NULL, paired, NULL);
	return FALSE;
}

static void command(char *line)
{
	char path[128];

	g_strstrip(line);
	if (target[0])		/* busy with one: let it finish */
		return;
	if (!strcmp(line, "scan")) {
		if (!adapter[0] || scan_end)
			return;
		scan_end = g_get_monotonic_time() + SCAN_SECONDS * G_USEC_PER_SEC;
		set("scan", "Put the controller in pairing mode.");
		later = g_timeout_add(radio(TRUE) ? 2200 : 1, scan_start, NULL);
	} else if (!strcmp(line, "stop")) {
		scan_stop();
		radio(FALSE);
		set("idle", "%s", "");
	} else if (g_str_has_prefix(line, "forget ") && path_of(line + 7, path, sizeof(path))) {
		run(adapter, ADAPTER, "RemoveDevice", g_variant_new("(o)", path));
	} else if (g_str_has_prefix(line, "pair ") && path_of(line + 5, path, sizeof(path))) {
		scan_stop();
		g_strlcpy(target, path, sizeof(target));
		set("pairing", "Pairing...");
		later = g_timeout_add(radio(TRUE) ? 2200 : 1, pair_start, NULL);
	}
	show();
}

static gboolean on_input(GIOChannel *ch, GIOCondition cond, gpointer data)
{
	char *line = NULL;
	GIOStatus s;

	(void)cond; (void)data;
	while ((s = g_io_channel_read_line(ch, &line, NULL, NULL, NULL)) == G_IO_STATUS_NORMAL) {
		command(line);
		g_free(line);
	}
	if (s == G_IO_STATUS_AGAIN)
		return TRUE;
	g_main_loop_quit(loop);
	return FALSE;
}

static gboolean tick(gpointer data)
{
	static int n;

	(void)data;
	if (pause_time && g_get_monotonic_time() - pause_time > 30 * G_USEC_PER_SEC)
		radio(TRUE);
	if (scan_end && g_get_monotonic_time() > scan_end) {
		scan_stop();
		radio(FALSE);
		set("idle", "%s", "");
	}
	if (scan_end || target[0] || n++ % 5 == 0)
		show();
	return TRUE;
}

int main(void)
{
	GError *err = NULL;
	GIOChannel *in = g_io_channel_unix_new(0);
	GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(agent_xml, NULL);

	if (g_getenv("DOOMPAD_PAUSE"))	/* for a test on a PC */
		pause_file = g_getenv("DOOMPAD_PAUSE");
	bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &err);
	if (!bus) {
		fprintf(stderr, "doompad: %s\n", err->message);
		return 1;
	}
	g_dbus_connection_register_object(bus, AGENT_PATH, info->interfaces[0], &agent_vtable, NULL, NULL, NULL);
	shown = g_string_new(NULL);
	loop = g_main_loop_new(NULL, FALSE);
	g_io_channel_set_flags(in, G_IO_FLAG_NONBLOCK, NULL);
	g_io_add_watch(in, G_IO_IN | G_IO_HUP | G_IO_ERR, on_input, NULL);
	g_timeout_add_seconds(2, tick, NULL);
	show();
	g_main_loop_run(loop);
	scan_stop();
	radio(FALSE);
	return 0;
}
