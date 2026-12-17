import logging
import tools.helpers.props
import tools.helpers.ipc
import tools.interfaces
import dbus

def get(args):
    try:
        tools.helpers.ipc.DBusSessionService()

        cm = tools.helpers.ipc.DBusContainerService()
        session = cm.GetSession()
        if session["state"] == "FROZEN":
            cm.Unfreeze()

        if args.key in ("ro.sf.lcd_density", "persist.linstack.lcd_density", "persist.waydroid.lcd_density"):
            platformService = tools.interfaces.IPlatform.get_service(args)
            if platformService:
                forced = platformService.settingsGetString(0, "display_density_forced")
                if forced and forced.strip().isdigit():
                    print(forced.strip())
                    if session["state"] == "FROZEN":
                        cm.Freeze()
                    return

        ret = tools.helpers.props.get(args, args.key)
        if ret:
            print(ret)

        if session["state"] == "FROZEN":
            cm.Freeze()
    except (dbus.DBusException, KeyError):
        logging.error("LinStack session is stopped")

def set(args):
    try:
        tools.helpers.ipc.DBusSessionService()

        cm = tools.helpers.ipc.DBusContainerService()
        session = cm.GetSession()
        if session["state"] == "FROZEN":
            cm.Unfreeze()

        if args.key in ("ro.sf.lcd_density", "persist.linstack.lcd_density", "persist.waydroid.lcd_density"):
            tools.helpers.props.set(args, "persist.linstack.lcd_density", args.value)
            platformService = tools.interfaces.IPlatform.get_service(args)
            if platformService:
                platformService.settingsPutString(0, "display_density_forced", str(args.value))
        else:
            tools.helpers.props.set(args, args.key, args.value)

        if session["state"] == "FROZEN":
            cm.Freeze()
    except (dbus.DBusException, KeyError):
        logging.error("LinStack session is stopped")
