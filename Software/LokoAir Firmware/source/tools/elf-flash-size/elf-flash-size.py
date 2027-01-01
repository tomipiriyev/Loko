#!/usr/bin/env python3
"""Report linker-generated memory usage information from ELF files."""

import argparse
import csv
import json
import os
import sys

from elftools.elf.elffile import ELFFile


LAYOUT_SYMBOLS = {
    "flash_used": "__layout_info_flash_used",
    "heap_size": "__layout_info_heap_size",
    "stack_size": "__layout_info_stack_size",
}

FLASH_CAPACITY_SYMBOL = "_flash_size"
FLASH_USAGE_KEY = "_flash_usage"


def find_symbol_addresses(elf_file_path, symbol_names):
    """Return the values of the requested symbols from an ELF file.

    Linker-defined layout symbols normally live in .symtab. Looking at
    all symbol-table sections also handles ELF files that only retain a
    dynamic symbol table.
    """
    requested_symbols = set(symbol_names)
    found_symbols = {}

    with open(elf_file_path, "rb") as file:
        elf_file = ELFFile(file)
        symbol_tables = [
            section for section in elf_file.iter_sections()
            if section["sh_type"] in ("SHT_SYMTAB", "SHT_DYNSYM")
        ]

        if not symbol_tables:
            raise ValueError(
                "No symbol table found in ELF file: {}".format(elf_file_path)
            )

        for symbol_table in symbol_tables:
            for symbol in symbol_table.iter_symbols():
                if symbol.name in requested_symbols:
                    found_symbols[symbol.name] = symbol["st_value"]

    missing_symbols = requested_symbols - set(found_symbols)
    if missing_symbols:
        missing = ", ".join(sorted(missing_symbols))
        raise ValueError(
            "Symbols not found in {}: {}".format(elf_file_path, missing)
        )

    return found_symbols


def find_symbol_address(elf_file_path, symbol_name):
    """Return one symbol value from an ELF file."""
    return find_symbol_addresses(elf_file_path, [symbol_name])[symbol_name]


def parse_json(json_file_path):
    with open(json_file_path, "r", encoding="utf-8") as file:
        data = json.load(file)

    if not isinstance(data, dict):
        raise ValueError("Configuration must contain a JSON object.")
    return data


def generate_csv_header(elf_files):
    """Return the CSV columns in the same order as a data row."""
    header = ["Version"]
    for elf in elf_files:
        name = elf["name"]
        header.extend([
            "{}_flash_used".format(name),
            "{}_heap_size".format(name),
            "{}_stack_size".format(name),
        ])
    return header


def append_csv(csv_file_path, csv_row):
    parent_directory = os.path.dirname(csv_file_path)
    if parent_directory:
        os.makedirs(parent_directory, exist_ok=True)

    with open(csv_file_path, "a", newline="", encoding="utf-8") as file:
        csv.writer(file).writerow(csv_row)


def reset_csv_history_if_needed(csv_file_path, expected_header, force):
    """Back up and clear the CSV history if its header no longer matches
    the configured ELF files (e.g. an ELF was added/removed/renamed in the
    jconfig). Returns True if the file was backed up and removed."""
    if not (os.path.isfile(csv_file_path) and os.path.getsize(csv_file_path) > 0):
        return False

    with open(csv_file_path, mode="r", newline="", encoding="utf-8") as file:
        header = next(csv.reader(file), None)

    if header is None or [name.strip() for name in header] == expected_header:
        return False

    if not force:
        raise ValueError(
            "CSV header does not match the configured ELF files in {}. "
            "Pass --force to back it up and start a new history."
            .format(csv_file_path)
        )

    backup_path = csv_file_path + ".bak"
    print(
        "warning: CSV header does not match the configured ELF files in {}. "
        "--force given: backing up old history to {} and starting a new one."
        .format(csv_file_path, backup_path),
        file=sys.stderr,
    )
    os.replace(csv_file_path, backup_path)
    return True


def get_last_row_from_csv(csv_file_path, expected_header=None):
    last_row = None

    with open(csv_file_path, mode="r", newline="", encoding="utf-8") as file:
        reader = csv.DictReader(file)
        if reader.fieldnames is None:
            return None

        if expected_header is not None and reader.fieldnames != expected_header:
            raise ValueError(
                "CSV header does not match the configured ELF files in {}"
                .format(csv_file_path)
            )

        for row in reader:
            last_row = row

    return last_row


def validate_configuration(json_data):
    required_keys = ("elf_files", "json_diff_file", "csv_file")
    missing_keys = [key for key in required_keys if key not in json_data]
    if missing_keys:
        raise ValueError(
            "Missing configuration key(s): {}".format(", ".join(missing_keys))
        )

    elf_files = json_data["elf_files"]
    if not isinstance(elf_files, list) or not elf_files:
        raise ValueError(
            "Configuration key 'elf_files' must be a non-empty list.")

    names = set()
    paths = {}
    for elf in elf_files:
        if not isinstance(elf, dict) or not elf.get("name") or not elf.get("path"):
            raise ValueError("Each ELF entry must contain a name and path.")
        if elf["name"] in names:
            raise ValueError("Duplicate ELF name: {}".format(elf["name"]))

        normalized_path = os.path.normpath(elf["path"])
        if normalized_path in paths:
            raise ValueError(
                "ELF path '{}' is used by both '{}' and '{}'.".format(
                    elf["path"], paths[normalized_path], elf["name"]
                )
            )

        names.add(elf["name"])
        paths[normalized_path] = elf["name"]


def get_layout_info(elf_file_path):
    symbol_names = list(LAYOUT_SYMBOLS.values())
    symbol_names.append(FLASH_CAPACITY_SYMBOL)
    symbol_values = find_symbol_addresses(elf_file_path, symbol_names)

    layout_info = {
        key: symbol_values[symbol_name]
        for key, symbol_name in LAYOUT_SYMBOLS.items()
    }
    layout_info["flash_capacity"] = symbol_values[FLASH_CAPACITY_SYMBOL]
    return layout_info


def main():
    parser = argparse.ArgumentParser(
        description="Report flash, heap, and stack usage from ELF files."
    )
    parser.add_argument(
        "-j", "--jconfig", required=True, help="JSON configuration file"
    )
    parser.add_argument(
        "--diff", action="store_true", help="Generate a diff JSON file"
    )
    parser.add_argument(
        "-v", "--version", default="Version None", help="Commit version"
    )
    parser.add_argument(
        "--force", action="store_true",
        help="Back up and reset the CSV history if its header no longer "
             "matches the configured ELF files, instead of erroring out"
    )
    args = parser.parse_args()

    json_data = parse_json(args.jconfig)
    validate_configuration(json_data)
    elf_files = json_data["elf_files"]
    expected_header = generate_csv_header(elf_files)

    # Paths in the existing configuration are repository-root relative. Keep
    # that behavior while allowing absolute paths as well.
    working_directory = os.getcwd()
    csv_file = os.path.abspath(
        os.path.join(working_directory, json_data["csv_file"])
    )
    json_diff_file = os.path.abspath(
        os.path.join(working_directory, json_data["json_diff_file"])
    )

    new_info = {"Version": args.version}
    flash_usage = {}
    csv_row = [args.version]

    for elf in elf_files:
        elf_file_path = os.path.abspath(
            os.path.join(working_directory, elf["path"])
        )
        if not os.path.isfile(elf_file_path):
            raise ValueError(
                "ELF file does not exist: {}".format(elf_file_path))

        layout_info = get_layout_info(elf_file_path)
        flash_used = layout_info["flash_used"]
        flash_capacity = layout_info["flash_capacity"]
        flash_free = flash_capacity - flash_used
        if flash_capacity <= 0 or flash_free < 0:
            raise ValueError(
                "Invalid flash usage for '{}': used={}, capacity={}.".format(
                    elf["name"], flash_used, flash_capacity
                )
            )

        flash_usage[elf["name"]] = {
            "used": flash_used,
            "capacity": flash_capacity,
            "free": flash_free,
        }

        print(
            "{}:\t Flash used: {} bytes\t Flash free: {} bytes\t "
            "Heap size: {} bytes\t Stack size: {} bytes".format(
                elf["name"],
                flash_used,
                flash_free,
                layout_info["heap_size"],
                layout_info["stack_size"],
            )
        )

        for metric in LAYOUT_SYMBOLS:
            column_name = "{}_{}".format(elf["name"], metric)
            value = layout_info[metric]
            new_info[column_name] = value
            csv_row.append(value)

    if args.diff:
        history_was_reset = reset_csv_history_if_needed(
            csv_file, expected_header, args.force)

        if history_was_reset or not os.path.isfile(csv_file):
            if not args.force:
                raise ValueError(
                    "CSV history file does not exist: {}".format(csv_file))

            print(
                "warning: no comparable history yet; reporting a zero diff "
                "and seeding a new baseline row.", file=sys.stderr,
            )
            diff_info = {
                key: 0 for key in new_info if key != "Version"
            }

            append_csv(csv_file, expected_header)
            append_csv(csv_file, csv_row)
        else:
            last_row = get_last_row_from_csv(csv_file, expected_header)
            if not last_row:
                raise ValueError(
                    "CSV history file has no data rows: {}".format(csv_file))

            diff_info = {}
            for key, current_value in new_info.items():
                if key == "Version":
                    continue

                previous_value = last_row.get(key)
                if previous_value is None or previous_value == "":
                    raise ValueError(
                        "CSV history row is missing value for '{}'.".format(
                            key)
                    )
                try:
                    diff_info[key] = current_value - int(previous_value)
                except ValueError:
                    raise ValueError(
                        "CSV history value for '{}' is not an integer: {}".format(
                            key, previous_value
                        )
                    )

        diff_info[FLASH_USAGE_KEY] = flash_usage

        parent_directory = os.path.dirname(json_diff_file)
        if parent_directory:
            os.makedirs(parent_directory, exist_ok=True)
        with open(json_diff_file, "w", encoding="utf-8") as file:
            json.dump(diff_info, file, indent=4)
            file.write("\n")
        return 0

    reset_csv_history_if_needed(csv_file, expected_header, args.force)

    if os.path.exists(csv_file) and os.path.getsize(csv_file) > 0:
        # Refuse to append to a history generated for a different set/order of
        # ELF files; otherwise future diffs silently compare the wrong values.
        get_last_row_from_csv(csv_file, expected_header)
    else:
        append_csv(csv_file, expected_header)

    append_csv(csv_file, csv_row)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, TypeError) as error:
        print("error: {}".format(error), file=sys.stderr)
        sys.exit(1)
