# SPDX-License-Identifier: MIT
{ sqlite, testers }:
testers.runNixOSTest {
  name = "cuptime";

  nodes.machine = {
    imports = [ ./module.nix ];
    environment.systemPackages = [ sqlite ];
    services.cuptime.enable = true;
    users.users.alice.isNormalUser = true;

    system.switch.enable = true;
    specialisation.timer.configuration.services.cuptime.timer = {
      onCalendar = [
        "hourly"
        "*-*-* 12:34:00"
      ];
      accuracySec = "1min";
    };
  };

  testScript =
    { nodes, ... }:
    let
      inherit (nodes.machine.services.cuptime) package timer;
    in
    ''
      import json
      import re


      def summary():
          # any user can read the database
          return json.loads(machine.succeed("su - alice -c 'cuptime -j -s'"))["summary"]


      def check(startups, ok, bad):
          machine.wait_for_unit("multi-user.target")
          machine.wait_for_unit("cuptime.service")
          machine.wait_for_unit("cuptime.timer")
          s = summary()
          actual = (s["startups"], s["ok_shutdowns"], s["bad_shutdowns"])
          assert actual == (startups, ok, bad), f"unexpected summary: {s}"


      def timer():
          calendar = machine.succeed("systemctl show -P TimersCalendar cuptime.timer")
          accuracy = machine.succeed("systemctl show -P AccuracyUSec cuptime.timer")
          return sorted(re.findall(r"OnCalendar=(.*?) ;", calendar)), accuracy.strip()


      with subtest("first boot is recorded"):
          check(1, 0, 0)
          machine.succeed("test \"$(stat -c %U:%G:%a /var/lib/cuptime/cuptime.db)\" = cuptime:cuptime:644")

      with subtest("timer runs the sync service"):
          machine.succeed("systemctl show -P Triggers cuptime.timer | grep -Fx cuptime-sync.service")
          machine.succeed("systemctl start cuptime-sync.service")

      with subtest("timer defaults match the packaged timer"):
          unit = "${package}/lib/systemd/system/cuptime.timer"
          machine.succeed(f"grep -Fx 'OnCalendar=${timer.onCalendar}' {unit}")
          machine.succeed(f"grep -Fx 'AccuracySec=${timer.accuracySec}' {unit}")

      with subtest("timer options replace the packaged schedule"):
          t = timer()
          assert t == (["*-*-* *:00/5:00"], "15s"), f"unexpected default timer: {t}"
          machine.succeed("/run/booted-system/specialisation/timer/bin/switch-to-configuration test")
          machine.wait_for_unit("cuptime.timer")
          t = timer()
          assert t == (["*-*-* *:00:00", "*-*-* 12:34:00"], "1min"), f"unexpected timer: {t}"

      with subtest("restarting the service keeps the boot running"):
          # A scheduled sync could clear a stale graceful marker before we read it.
          machine.succeed("systemctl stop cuptime.timer cuptime-sync.service")
          machine.succeed("systemctl restart cuptime.service")
          # The CLI always reports the live boot as running, even if endst is still 1.
          boot_id = machine.succeed("cat /proc/sys/kernel/random/boot_id").strip()
          stored = machine.succeed(
              "sqlite3 -readonly /var/lib/cuptime/cuptime.db 'SELECT bootid, endst FROM tuptime'"
          ).strip()
          assert stored == f"{boot_id}|-1", f"unexpected stored boot after restart: {stored!r}"
          machine.succeed("systemctl start cuptime.timer")
          check(1, 0, 0)

      with subtest("clean shutdown is recorded as ok"):
          machine.shutdown()
          machine.start()
          check(2, 1, 0)

      with subtest("crash is recorded as bad"):
          machine.crash()
          machine.start()
          check(3, 1, 1)
    '';
}
