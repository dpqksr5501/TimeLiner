"""Check recorded UE 5.8 client PIE sessions and native Windows exit codes."""

import argparse
from collections import Counter
from pathlib import Path
import re


LOG_SEVERITY = re.compile(r"\b(Log\w+): (Warning|Error|Fatal):")
NONDEFAULT_OPTIONS = re.compile(
    r"(?<!\S)-(?:unattended|SWCoreTaskNotifications|ExecutePythonScript|"
    r"binnedmalloc\d*|ansimalloc|nullrhi|culture|language|locale|LogCmds)(?=[=\s]|$)",
    re.IGNORECASE,
)


def check_run(log_path, exit_code):
    warnings = Counter()
    failures = []
    joined = False
    played = False
    tore_down = False
    closed = False
    korean = False
    saw_command_line = False

    with log_path.open(encoding="utf-8-sig", errors="replace") as log:
        for line in log:
            if match := LOG_SEVERITY.search(line):
                warnings[match.groups()] += 1
            if "LogInit: Command Line:" in line:
                saw_command_line = True
                if match := NONDEFAULT_OPTIONS.search(line):
                    failures.append(f"Non-default editor option {match[0]}")
            if "LogInit: Using OS detected language (ko" in line:
                korean = True
            if "LogNet: Join succeeded:" in line:
                joined = True
            if "LogPlayLevel: PIE: Created PIE world" in line and "UEDPIE_" in line:
                played = True
            if "LogWorld: BeginTearingDown" in line and "UEDPIE_" in line:
                tore_down = True
            if "Log file closed" in line:
                closed = True

    for passed, reason in (
        (saw_command_line, "Editor command line not recorded"),
        (korean, "Korean startup language not observed"),
        (played, "PIE world creation not observed"),
        (joined, "Client join not observed"),
        (tore_down, "PIE world teardown not observed"),
        (closed, "Editor log did not close"),
        (exit_code == 0, f"Windows exit code 0x{exit_code:08X}"),
    ):
        if not passed:
            failures.append(reason)
    failures.extend(
        f"{category} {severity}: {count}"
        for (category, severity), count in sorted(warnings.items())
    )
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path, help="Text file with one 'log-stem exit-code' pair per line")
    args = parser.parse_args()

    runs = {}
    for row in args.results.read_text(encoding="utf-8-sig").splitlines():
        if not row.strip():
            continue
        name, code = row.split()
        if Path(name).name != name or name in runs:
            parser.error(f"Invalid or duplicate log stem: {name}")
        runs[name] = int(code, 0) & 0xFFFFFFFF

    if len(runs) < 2:
        parser.error("At least two independent editor runs are required")

    passed = True
    for name, code in runs.items():
        log_path = args.results.with_name(f"{name}.log")
        failures = check_run(log_path, code) if log_path.is_file() else ["Editor log missing"]
        print(f"{name} {'FAIL' if failures else 'PASS'}")
        for failure in failures:
            print(f"  {failure}")
        passed &= not failures
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
