# myz

A tar-like archiver for Linux, written in C. It stores files, directories and symbolic links in a single `.myz` file, optionally compressed with gzip, and can append, extract, delete, query and list entries. For each entry it keeps the file metadata (permissions, owner, size, modification time) in an inode-like structure.

## Build

```bash
make
```

This builds `bin/myz`. It needs `gcc`, and `gzip` for compression. `make clean` removes the build files.

## Usage

```
myz {-c | -a | -x | -d | -q | -p | -m | -t} [-j] <archive.myz> [files and directories]
```

| Flag | Action |
|------|--------|
| `-c` | Create a new archive with the given files and directories |
| `-a` | Append files and directories to an existing archive |
| `-j` | With `-c` or `-a`: compress the files with gzip before storing them |
| `-x` | Extract the given entries into the current directory, or all entries if none are given |
| `-d` | Delete the given entries |
| `-q` | Report whether each given entry is in the archive |
| `-p` | Print the directory tree of the archive |
| `-m` | Print the directory tree with the metadata of each entry |
| `-t` | Print the internal layout of the archive (header and metadata), for debugging |

For example:

```bash
./bin/myz -c tests.myz tests
./bin/myz -p tests.myz
./bin/myz -q tests.myz tests/DirA
./bin/myz -d tests.myz tests/DirB
mkdir out && cd out && ../bin/myz -x ../tests.myz
```

## Archive format

```
| header | file data | myz_nodes | dir_nodes |
```

- **Header.** A fixed-size struct with the archive size, the offset of the metadata and the number of nodes.
- **File data.** The contents of all files, compressed or not, and the target paths of symbolic links.
- **myz_nodes.** One per file, directory or symbolic link, similar to a Linux inode. It keeps the information returned by `lstat` and, for files, the offset of their data. Hard links that are added in the same operation share one myz_node, so their data is stored once.
- **dir_nodes.** Fixed-size blocks of directory entries, each with a name and a myz_node index. A directory points to its first dir_node and to the number of dir_nodes it uses. The entries given on the command line form the root of the archive. The root's dir_nodes are kept at the end of the file, because the root is the only directory that grows on append.

The archive and the input files are accessed with `mmap`.

## Implementation notes

**Append.** Before changing the archive, myz scans everything it is about to add and computes the number of data bytes, myz_nodes and dir_nodes it needs. With `-j`, files are also compressed at this stage, by running `gzip` in a child process. Then it grows the file once with `ftruncate`, moves the metadata once to make room for the new data, and writes the new entries. This way most errors are caught before the archive is modified, and the metadata is moved only once, no matter how many entries are added.

**Delete.** Deleting a file leaves two holes in the archive: its data and its myz_node. Deleting a directory leaves holes for everything under it. myz collects all holes, sorts them by offset and closes them in a single pass: each segment between two holes moves left by the total size of the holes before it. So every byte is moved at most once.

## Behavior and limitations

- **Duplicates and versioning.** Repeated paths or subdirectories given in the same operation are stored once. Appending a path that already exists adds a new version, as in `tar`. Extract restores all versions, adding a number to a name if it already exists in the current directory, and delete removes the oldest one.
- **Links.** Symbolic links are stored as links and are not followed. Hard links are deduplicated only within a single create or append, and are extracted as separate files.
- **Input constraints.** The archive itself (or a directory containing it) must not be part of the input. With `-j`, input filenames cannot end in `.gz`, because temporary compressed files are created alongside the originals.
- **Safety.** The archive is modified in place without a backup, so an interrupted operation can leave it corrupted. Malformed or malicious archives are not detected.

## Code

- `src/main.c`: argument parsing
- `src/myz.c`: the operations (create, append, extract, delete, query, print)
- `src/myz_dirs.c`: scanning, adding and deleting directories
- `src/myz_files.c`: file data, compression and shifting bytes inside the archive
- `src/adt_vector.c`: a small generic vector
- `include/myz_types.h`: the structs stored in the archive
