# 🖴 VSFS File System Checker

A low-level filesystem consistency checker and repair tool implemented in C for the Very Simple File System (VSFS).

This project validates filesystem metadata structures including superblocks, inode bitmaps, data block bitmaps, and inode block references. It can also automatically repair detected inconsistencies.

---

## ✨ Features

- Superblock validation
- Inode bitmap consistency checking
- Data bitmap verification
- Bad block detection
- Duplicate block detection
- Automatic filesystem repair
- Memory-mapped file access using `mmap`
- Low-level Linux filesystem operations

---

## 🛠️ Technologies Used

- C Programming
- Linux System Calls
- Memory Mapping (`mmap`)
- File System Structures
- Bitmap Manipulation

---

## 📂 File System Components

The checker validates:

- Superblock
- Inode Table
- Inode Bitmap
- Data Bitmap
- Data Blocks

---

## 🚀 How to Compile

```bash
gcc vsfs_checker.c -o vsfs_checker
```

---

## ▶️ How to Run

```bash
./vsfs_checker vsfs.img
```

---

## 🔍 Validation Checks

The tool performs several consistency checks:

- Invalid magic numbers
- Corrupted superblock metadata
- Unused but allocated blocks
- Referenced but unallocated blocks
- Invalid inode references
- Duplicate block references
- Bad block addresses

---

## 🛠️ Repair Mechanism

If inconsistencies are detected, the tool attempts to:

- Rebuild inode bitmap
- Rebuild data bitmap
- Correct invalid metadata
- Remove invalid block references
- Restore filesystem consistency

---

## 📚 Learning Outcomes

This project helped demonstrate concepts of:

- Operating Systems
- File System Design
- Storage Management
- Memory Mapping
- Systems Programming
- Error Detection & Recovery

---

## 👩‍💻 Developer

Developed by Tanjina Faria.