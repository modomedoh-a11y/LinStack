import sys
from tools import container
from tools.helper import shell
from tools.logger import Logger


class AndroidId:
    def get_id(self):
        if container.is_running():
            try:
                queryout = shell(
                    arg="sqlite3 /data/data/com.google.android.gsf/databases/gservices.db \"select * from main where name = 'android_id';\"",
                    env="ANDROID_RUNTIME_ROOT=/apex/com.android.runtime ANDROID_DATA=/data ANDROID_TZDATA_ROOT=/apex/com.android.tzdata ANDROID_I18N_ROOT=/apex/com.android.i18n"
                )
            except Exception as e:
                Logger.error(f"Failed to query Google Services ID from LinStack shell: {e}")
                sys.exit(1)
        else:
            Logger.error("Please make sure LinStack is running and GApps has been installed!")
            sys.exit(1)

        device_id = ""
        for line in queryout.splitlines():
            line = line.strip()
            if "android_id|" in line:
                device_id = line.split("android_id|", 1)[1].strip()
                break
            elif line.isdigit():
                device_id = line
                break

        if not device_id:
            Logger.error("Google Device ID not found. Make sure GApps is installed and Google Services has initialized.")
            sys.exit(1)

        print(device_id)
        print("   ^----- Open https://google.com/android/uncertified/?pli=1")
        print("          Login with your google id then submit the form with id shown above")
