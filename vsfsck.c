#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>

#define BLOCK_SIZE 4096
#define TOTAL_BLOCKS 64
#define INODE_SIZE 256
#define MAGIC_NUMBER 0xD34D
#define INODE_COUNT (5 * BLOCK_SIZE / INODE_SIZE)
#define DATA_BLOCKS_START 8
#define INODE_TABLE_START 3
#define INODE_TABLE_BLOCKS 5

typedef struct {
    uint16_t magic;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t inode_bitmap_block;
    uint32_t data_bitmap_block;
    uint32_t inode_table_start;
    uint32_t first_data_block;
    uint32_t inode_size;
    uint32_t inode_count;
    uint8_t reserved[4058];
} Superblock;

typedef struct {
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t size;
    uint32_t atime;
    uint32_t ctime;
    uint32_t mtime;
    uint32_t dtime;
    uint32_t links_count;
    uint32_t blocks_count;
    uint32_t direct[1];
    uint32_t indirect;
    uint32_t double_indirect;
    uint32_t triple_indirect;
    uint8_t reserved[156];
} Inode;

typedef struct {
    int fd;
    void *image;
    size_t size;
    uint8_t *inode_bitmap;
    uint8_t *data_bitmap;
    int errors;
} FSContext;

void report_error(const char *msg) {
    fprintf(stderr, "ERROR: %s\n", msg);
}

int validate_superblock(FSContext *ctx, Superblock *sb) {
    int errors = 0;
    if (sb->magic != MAGIC_NUMBER) {
        report_error("Invalid magic number");
        errors++;
    }
    if (sb->block_size != BLOCK_SIZE) {
        report_error("Invalid block size");
        errors++;
    }
    if (sb->total_blocks != TOTAL_BLOCKS) {
        report_error("Invalid total blocks");
        errors++;
    }
    if (sb->inode_bitmap_block != 1) {
        report_error("Invalid inode bitmap block");
        errors++;
    }
    if (sb->data_bitmap_block != 2) {
        report_error("Invalid data bitmap block");
        errors++;
    }
    if (sb->inode_table_start != INODE_TABLE_START) {
        report_error("Invalid inode table start");
        errors++;
    }
    if (sb->first_data_block != DATA_BLOCKS_START) {
        report_error("Invalid first data block");
        errors++;
    }
    if (sb->inode_size != INODE_SIZE) {
        report_error("Invalid inode size");
        errors++;
    }
    if (sb->inode_count != INODE_COUNT) {
        report_error("Invalid inode count");
        errors++;
    }
    return errors;
}

int get_bit(uint8_t *bitmap, uint32_t index) {
    return (bitmap[index / 8] >> (index % 8)) & 1;
}

void set_bit(uint8_t *bitmap, uint32_t index) {
    bitmap[index / 8] |= (1 << (index % 8));
}

void collect_inode_blocks(FSContext *ctx, Inode *inode, uint32_t inode_num, uint32_t *block_usage, int *duplicate_blocks) {
    if (inode->direct[0] != 0) {
        if (inode->direct[0] >= TOTAL_BLOCKS) {
            char msg[100];
            sprintf(msg, "Inode %u: Invalid direct block %u", inode_num, inode->direct[0]);
            report_error(msg);
            ctx->errors++;
        } else {
            if (block_usage[inode->direct[0]]++) {
                char msg[100];
                sprintf(msg, "Block %u referenced multiple times", inode->direct[0]);
                report_error(msg);
                (*duplicate_blocks)++;
            }
        }
    }
}

int check_data_bitmap(FSContext *ctx) {
    uint32_t block_usage[TOTAL_BLOCKS] = {0};
    int duplicate_blocks = 0;
    int errors = 0;

    for (uint32_t i = 0; i < DATA_BLOCKS_START; i++) {
        block_usage[i] = 1;
    }

    for (uint32_t i = 0; i < INODE_COUNT; i++) {
        if (get_bit(ctx->inode_bitmap, i)) {
            Inode *inode = (Inode *)(ctx->image + INODE_TABLE_START * BLOCK_SIZE + i * INODE_SIZE);
            if (inode->links_count > 0 && inode->dtime == 0) {
                collect_inode_blocks(ctx, inode, i, block_usage, &duplicate_blocks);
            }
        }
    }


    for (uint32_t i = DATA_BLOCKS_START; i < TOTAL_BLOCKS; i++) {
        int bitmap_bit = get_bit(ctx->data_bitmap, i - DATA_BLOCKS_START);
        if (bitmap_bit && !block_usage[i]) {
            char msg[100];
            sprintf(msg, "Block %u marked used in bitmap but not referenced", i);
            report_error(msg);
            errors++;
        }
        if (!bitmap_bit && block_usage[i]) {
            char msg[100];
            sprintf(msg, "Block %u referenced but not marked in bitmap", i);
            report_error(msg);
            errors++;
        }
    }

    ctx->errors += errors + duplicate_blocks;
    return errors;
}

int check_inode_bitmap(FSContext *ctx) {
    int errors = 0;
    for (uint32_t i = 0; i < INODE_COUNT; i++) {
        Inode *inode = (Inode *)(ctx->image + INODE_TABLE_START * BLOCK_SIZE + i * INODE_SIZE);
        int bitmap_bit = get_bit(ctx->inode_bitmap, i);
        int is_valid = (inode->links_count > 0 && inode->dtime == 0);
        
        if (bitmap_bit && !is_valid) {
            char msg[100];
            sprintf(msg, "Inode %u marked used but invalid", i);
            report_error(msg);
            errors++;
        }
        if (!bitmap_bit && is_valid) {
            char msg[100];
            sprintf(msg, "Inode %u valid but not marked in bitmap", i);
            report_error(msg);
            errors++;
        }
    }
    ctx->errors += errors;
    return errors;
}

int check_bad_blocks(FSContext *ctx) {
    int errors = 0;
    for (uint32_t i = 0; i < INODE_COUNT; i++) {
        if (get_bit(ctx->inode_bitmap, i)) {
            Inode *inode = (Inode *)(ctx->image + INODE_TABLE_START * BLOCK_SIZE + i * INODE_SIZE);
            if (inode->direct[0] >= TOTAL_BLOCKS) {
                char msg[100];
                sprintf(msg, "Inode %u: Bad block number %u", i, inode->direct[0]);
                report_error(msg);
                errors++;
            }
        }
    }
    ctx->errors += errors;
    return errors;
}

void fix_errors(FSContext *ctx) {
    // Reset error count for fix attempt
    ctx->errors = 0;
    
    Superblock *sb = (Superblock *)ctx->image;
    sb->magic = MAGIC_NUMBER;
    sb->block_size = BLOCK_SIZE;
    sb->total_blocks = TOTAL_BLOCKS;
    sb->inode_bitmap_block = 1;
    sb->data_bitmap_block = 2;
    sb->inode_table_start = INODE_TABLE_START;
    sb->first_data_block = DATA_BLOCKS_START;
    sb->inode_size = INODE_SIZE;
    sb->inode_count = INODE_COUNT;

    // Rebuild bitmaps
    memset(ctx->inode_bitmap, 0, BLOCK_SIZE);
    memset(ctx->data_bitmap, 0, BLOCK_SIZE);
    
    uint32_t block_usage[TOTAL_BLOCKS] = {0};
    for (uint32_t i = 0; i < DATA_BLOCKS_START; i++) {
        block_usage[i] = 1;
    }

    for (uint32_t i = 0; i < INODE_COUNT; i++) {
        Inode *inode = (Inode *)(ctx->image + INODE_TABLE_START * BLOCK_SIZE + i * INODE_SIZE);
        if (inode->links_count > 0 && inode->dtime == 0) {
            set_bit(ctx->inode_bitmap, i);
            if (inode->direct[0] < TOTAL_BLOCKS && inode->direct[0] >= DATA_BLOCKS_START) {
                set_bit(ctx->data_bitmap, inode->direct[0] - DATA_BLOCKS_START);
                block_usage[inode->direct[0]] = 1;
            } else {
                inode->direct[0] = 0;
            }
        } else {
            inode->links_count = 0;
            inode->direct[0] = 0;
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <vsfs.img>\n", argv[0]);
        return 1;
    }

    FSContext ctx = {0};
    ctx.fd = open(argv[1], O_RDWR);
    if (ctx.fd < 0) {
        perror("Failed to open image");
        return 1;
    }

    struct stat st;
    fstat(ctx.fd, &st);
    ctx.size = st.st_size;
    if (ctx.size < TOTAL_BLOCKS * BLOCK_SIZE) {
        report_error("Image file too small");
        close(ctx.fd);
        return 1;
    }

    ctx.image = mmap(NULL, ctx.size, PROT_READ | PROT_WRITE, MAP_SHARED, ctx.fd, 0);
    if (ctx.image == MAP_FAILED) {
        perror("Failed to map image");
        close(ctx.fd);
        return 1;
    }

    ctx.inode_bitmap = (uint8_t *)(ctx.image + BLOCK_SIZE);
    ctx.data_bitmap = (uint8_t *)(ctx.image + 2 * BLOCK_SIZE);

    printf("Checking VSFS image...\n");
    ctx.errors = 0;

    ctx.errors += validate_superblock(&ctx, (Superblock *)ctx.image);
    ctx.errors += check_inode_bitmap(&ctx);
    ctx.errors += check_data_bitmap(&ctx);
    ctx.errors += check_bad_blocks(&ctx);

    if (ctx.errors > 0) {
        printf("Found %d errors. Attempting to fix...\n", ctx.errors);
        fix_errors(&ctx);
        
        // Re-check after fixing
        ctx.errors = 0;
        validate_superblock(&ctx, (Superblock *)ctx.image);
        check_inode_bitmap(&ctx);
        check_data_bitmap(&ctx);
        check_bad_blocks(&ctx);
        
        printf("After repair: %d errors remaining\n", ctx.errors);
    } else {
        printf("No errors found\n");
    }

    munmap(ctx.image, ctx.size);
    close(ctx.fd);
    return ctx.errors ? 1 : 0;
}
