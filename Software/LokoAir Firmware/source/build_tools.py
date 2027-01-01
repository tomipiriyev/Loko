

from pathlib import Path
import subprocess
import threading
import time
import sys
import os

BUILD_DIR = 'build'
BIN_DIR = BUILD_DIR + '/out'
TEST_BUILD_DIR = BUILD_DIR + '/tests'
SRC_DIR = '.'
RELEASE_DIR = 'release/public'
MANUFACTURE_DIR = 'release/manufacture'
CMAKE_TOOLCHAIN_FILE = 'cmake/gcc_tools.cmake'
KEY_FILE = f'{SRC_DIR}/src/inc/bldr_app_key.h'

TARGETS = [
    {'name': 'loko', 'need_bldr': True, 'app_offset': 32*1024, 'encrypt_app': False},
    {'name': 'loko_e5', 'need_bldr': True,
        'app_offset': 32*1024, 'encrypt_app': False},
    # RF test lab firmware: public app hex only (loko_v<ver>.RF.test.hex), no manufacture image
    {'name': 'loko_rftest', 'need_bldr': False,
        'app_offset': 32*1024, 'encrypt_app': False,
        'release_name': 'loko', 'version_suffix': '.RF.test'},
]


verbose = False  # False  # True


def executer(*args):
    exec_str = ' '.join(args)
    if verbose:
        print("Execute: " + exec_str)
    return os.system(exec_str)


def copy_file(source_path, destination_path):
    print(f"Copying file from {source_path} to {destination_path}")
    try:
        # Open the source file in read-binary mode and destination file in write-binary mode
        with open(source_path, 'rb') as source_file:
            with open(destination_path, 'wb') as destination_file:
                # Read and write in chunks to handle large files efficiently
                while True:
                    chunk = source_file.read(1024)
                    if not chunk:
                        break
                    destination_file.write(chunk)
        print(f"File copied from {source_path} to {destination_path}")
    except FileNotFoundError:
        print(f"The file at {source_path} does not exist.")
    except PermissionError:
        print(f"Permission denied to copy the file to {destination_path}.")
    except Exception as e:
        print(f"An error occurred: {e}")


def check_gcc():
    gcc_path = os.getenv('GCC_PATH')
    if gcc_path is None:
        print("\tError! GCC_PATH not found!")
        print("\tPlease set correct GCC_PATH environment variable")
        return False

    print("\tGCC_PATH set to:", gcc_path)
    global GCC_PATH
    GCC_PATH = gcc_path

    # Add GCC bin to PATH
    os.environ['PATH'] = os.getenv(
        'PATH') + os.pathsep + gcc_path + '/bin' + os.pathsep

    return True


def get_app_bin_path(target):
    return f'{BIN_DIR}/{target["name"]}_app.bin'


def get_app_hex_path(target):
    return f'{BIN_DIR}/{target["name"]}_app.hex'


def get_bldr_bin_path(target):
    return f'{BIN_DIR}/{target["name"]}_bldr.bin'


def rename_and_copy_app_files(version_str):
    # loko_e5_1.294.hex
    executer('mkdir release')
    executer(f'mkdir {RELEASE_DIR}')
    for target in TARGETS:
        target_name = target['name']
        target_file = get_app_hex_path(target)
        release_name = target.get('release_name', target_name)
        new_name = f'{RELEASE_DIR}/{release_name}_{version_str}{target.get("version_suffix", "")}.hex'
        if target['encrypt_app'] == True:
            target_file = target_file.replace('.bin', '.ebf')
            new_name = new_name.replace('.bin', '.ebf')

        print('Rename: ' + target_file + ' to ' + new_name)
        os.rename(target_file, new_name)


def run_cmake_make_build():

    result = executer(f'cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE={CMAKE_TOOLCHAIN_FILE} -DTOOLCHAIN_PREFIX=\"{GCC_PATH}\"'
                      f' -S {SRC_DIR} -B {BUILD_DIR} -G\"Ninja\"')
    if result != 0:
        return 1

    result = executer(
        f'cmake --build {BUILD_DIR} --config Release --target all')
    if result != 0:
        return 1

    return 0


def run_test_build():

    result = executer(f'cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_CONFIG_UNIT_TESTS=1'
                      f' -S {SRC_DIR} -B {BUILD_DIR} -G\"Ninja\"')
    if result != 0:
        return 1

    result = executer(
        f'cmake --build {BUILD_DIR} --config Release --target generate-coverage')
    if result != 0:
        return 1

    return 0


def get_fw_version():
    try:
        tag = subprocess.run(
            ["git", "describe", "--tags", "--abbrev=0", "--match", "v*[0-9]*.*"],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True
        ).stdout.strip()
        if tag == None:
            print("WARNING: Git version not found, setting to v0.0.0")
            return "v0.0.0"

        # get commits count after TAG
        commits_count = subprocess.run(
            ["git", "rev-list", f"{tag}..HEAD", "--count"],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True
        ).stdout.strip()

        if tag.startswith('v') == False:
            tag = 'v' + tag

        # parser tag (v%d.%d.%d) and increase patch version by commits_count if there are commits after tag
        tag_parts = tag.lstrip('v').split('.')
        tag = f'v{tag_parts[0]}.{tag_parts[1]}.{int(tag_parts[2]) + int(commits_count)}'

        return tag
    except subprocess.CalledProcessError:
        print("WARNING: Git version not found, setting to v0.0.0")
        return "v0.0.0"


def add_crc_to_app():
    for target in TARGETS:
        app_path = get_app_bin_path(target)
        executer(
            f'python ./tools/crc_recorder/crc_recorder.py -i {app_path}')


def make_full_images(version_str):
    executer('mkdir release')
    executer(f'mkdir {MANUFACTURE_DIR}')
    for target in TARGETS:
        if target['need_bldr'] == True:
            app_path = get_app_bin_path(target)
            bldr_path = get_bldr_bin_path(target)
            full_image_path = f'{BUILD_DIR}/out/{target["name"]}_full_image_{version_str}.bin'
            app_offset = target['app_offset']
            executer(
                f'python ./tools/bin_concat/bin_concat.py -i {bldr_path}@0 {app_path}@{app_offset} -o {full_image_path} -p FF')
            copy_file(
                full_image_path, f'{MANUFACTURE_DIR}/{target["name"]}_full_image_{version_str}.bin')


def make_ebf():

    for target in TARGETS:
        if target['encrypt_app'] == True:
            app_path = get_app_bin_path(target)
            app_ebf_path = app_path.replace('.bin', '.ebf')
            executer(
                f'python ./tools/fw_encryptor/fw_encryptor.py -in {app_path} -out {app_ebf_path} -k {KEY_FILE}')


def make_c_array_from_bootloader():

    for target in TARGETS:
        if target['need_bldr'] == True:
            bldr_path = get_bldr_bin_path(target)
            bldr_c_file = f'{SRC_DIR}/src/bldr_utils/bootloader_{target["name"]}.c'
            executer(
                f'python ./tools/bin2hex/bin2hex.py -i {bldr_path} -o{bldr_c_file}')


def remove_artifact_folder():
    result = executer(f'rm -rf {BUILD_DIR}')
    if result != 0:
        return result

    result = executer(f'rm -rf {RELEASE_DIR}')
    if result != 0:
        return result

    return 0


def code_format():
    sources_root = SRC_DIR + '/Core'
    for root, dirs, files in os.walk(sources_root):
        for dir_name in dirs:
            subfolder_path = os.path.join(root, dir_name)
            if '3rd_party'not in subfolder_path:
                print(subfolder_path)
                executer(
                    f'clang-format --verbose -style=file:.clang-format -i {subfolder_path}/*.c {subfolder_path}/*.h')
    executer(
        f'clang-format --verbose -style=file:.clang-format -i {sources_root}/*.c {sources_root}/*.h')


def code_clean(root_folder_path):
    header_filter = ""  # -header-filter=.*"
    for root, dirs, files in os.walk(root_folder_path):
        for dir_name in dirs:
            subfolder_path = os.path.join(root, dir_name)
            print(subfolder_path)
            executer(
                f'clang-tidy -p {BUILD_DIR} {header_filter} -fix -fix-errors {subfolder_path}/*.c {subfolder_path}/*.h')
    executer(
        f'clang-tidy -p {BUILD_DIR} {header_filter} -fix -fix-errors {root_folder_path}/*.c {root_folder_path}/*.h')


def generate_release_notes():
    executer('cz changelog')

    return 0


def clean():
    executer(f'rm -rf {BUILD_DIR}')
    executer(f'rm -rf {RELEASE_DIR}')

    return 0


def is_repo_clean():
    return executer('git diff-index --quiet HEAD --') == 0


def commit_changes(commit_msg=None):
    if not commit_msg:
        version_str = get_fw_version()

        # parser tag (v%d.%d.%d) and increase patch version by 1
        version_str_parts = version_str.lstrip('v').split('.')
        version_str = f'v{version_str_parts[0]}.{version_str_parts[1]}.{int(version_str_parts[2]) + 1}'
        commit_msg = f'[BUILD] {version_str}'

    executer('git add .')
    return executer(f'git commit -am \"{commit_msg}\"')


def stage_release_preparation(link_bootloader):
    clean()
    generate_release_notes()
    code_format()
    result = build_firmware(link_bootloader)
    if result != 0:
        return result
    result = append_footprint_report()
    if result != 0:
        return result
    # single commit with changelog, formatting and footprint report
    return commit_changes()


def stage_release(link_bootloader):
    clean()
    return build_firmware(link_bootloader)


def build_firmware(link_bootloader):

    print('Checking GCC...')
    if check_gcc() == False:
        print('Can\'t find GCC')
        return 1

    version_str = get_fw_version()
    print(f"Current fw version: {version_str}")

    remove_artifact_folder()

    print("Build all...")
    result = run_cmake_make_build()
    if result != 0:
        return result

    if link_bootloader == True:
        print("Generate c-array and include it to code...")
        make_c_array_from_bootloader()

        print("Build app with new bootloader...")
        result = run_cmake_make_build()
        if result != 0:
            return result

    print("Add CRC to application binaries...")
    add_crc_to_app()

    print("Make full image binaries...")
    make_full_images(version_str)

    # print("Make EBF files...")
    # make_ebf()

    print(f"Add version({version_str}) to name...")
    rename_and_copy_app_files(version_str)

    return 0


def build_tests():
    remove_artifact_folder()
    return run_test_build()


def append_footprint_report(force=False):
    print("Append footprint report...")

    git_hash = subprocess.check_output(
        ["git", "rev-parse", "--short", "HEAD"],
        text=True,
    ).strip()
    version_str = f"{get_fw_version()}_{git_hash}"
    print(f"Current fw version: {version_str}")

    force_arg = " --force" if force else ""
    result = executer(
        f"python ./tools/elf-flash-size/elf-flash-size.py --jconfig ./tools/elf-flash-size/project-list.json --version {version_str}{force_arg}")

    return result


def generate_footprint_diff(force=False):
    print("Generate footprint diff...")

    force_arg = " --force" if force else ""
    stdout = executer(
        f"python ./tools/elf-flash-size/elf-flash-size.py --jconfig ./tools/elf-flash-size/project-list.json --diff{force_arg}")
    print(stdout)

    return 0


def gitlab_diff_print():

    generate_footprint_diff()

    print("Send diff info to MR...")

    executer("python ./tools/gitlab/gitlab_helper.py")

    return 0


def main():
    link_bootloader = False  # False  # True
    force = False
    print("-=Build tools=-")

    for i in range(1, len(sys.argv)):

        if sys.argv[i] == '--link-bootloader':
            link_bootloader = True
            print("Link bootloader enabled")
        elif sys.argv[i] == '--verbose':
            verbose = True
            print("Verbose enabled")
        elif sys.argv[i] == '--force':
            force = True
            print("Force enabled")

    for i in range(1, len(sys.argv)):
        print('argument:', i, 'value:', sys.argv[i])
        if sys.argv[i] == '--release-preparation':
            return stage_release_preparation(link_bootloader)
        elif sys.argv[i] == '--release':
            return stage_release(link_bootloader)
        elif sys.argv[i] == '--release-notes':
            return generate_release_notes()
        elif sys.argv[i] == '--code-format':
            return code_format()
        elif sys.argv[i] == '--code-clean':
            return code_clean(sys.argv[i + 1])
        elif sys.argv[i] == '--is-repo-clean':
            return is_repo_clean()
        elif sys.argv[i] == '--commit-changes':
            return commit_changes()
        elif sys.argv[i] == '--tests':
            return build_tests()
        elif sys.argv[i] == '--version':
            return get_fw_version()
        elif sys.argv[i] == '--append-footprint':
            return append_footprint_report(force)
        elif sys.argv[i] == '--diff-footprint':
            return generate_footprint_diff(force)
        elif sys.argv[i] == '--gitlab-diff-print':
            return gitlab_diff_print()

    return 1


if __name__ == '__main__':
    exit(main())
