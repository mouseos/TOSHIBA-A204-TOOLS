/* Switch eMMC PARTITION_ACCESS to boot partitions and dump them */
#define O_RDONLY    0
#define O_WRONLY    1
#define O_RDWR     2
#define O_CREAT    0x40
#define O_TRUNC    0x200
#define SYS_exit    1
#define SYS_read    3
#define SYS_write   4
#define SYS_open    5
#define SYS_close   6
#define SYS_ioctl   54
#define SYS_chmod   15
#define SYS_umask   60
#define SYS_fsync   118

static inline long sc1(long n,long a){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a):"memory");return r;}
static inline long sc2(long n,long a,long b){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b):"memory");return r;}
static inline long sc3(long n,long a,long b,long c){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c):"memory");return r;}

static void wstr(int fd,const char*s){int l=0;while(s[l])l++;sc3(SYS_write,fd,(long)s,l);}
static void wnum(int fd,long v){char b[16];int i=14;int n=v<0;unsigned long u=n?-v:v;b[i--]='\n';if(u==0)b[i--]='0';while(u>0){b[i--]='0'+(u%10);u/=10;}if(n)b[i--]='-';sc3(SYS_write,fd,(long)&b[i+1],14-i);}

#define _IOC(dir,type,nr,size) (((dir)<<30)|((size)<<16)|((type)<<8)|(nr))
#define MMC_IOC_CMD_VAL _IOC(3, 0xB3, 0, 72)

struct mmc_ioc_cmd {
    int write_flag;
    int is_acmd;
    unsigned int opcode;
    unsigned int arg;
    unsigned int response[4];
    unsigned int flags;
    unsigned int blksz;
    unsigned int blocks;
    unsigned int postsleep_min_us;
    unsigned int postsleep_max_us;
    unsigned int data_timeout_ns;
    unsigned int cmd_timeout_ms;
    unsigned int __pad;
    unsigned long long data_ptr;
};

/* CMD6: SWITCH - modify EXT_CSD */
#define MMC_SWITCH 6
/* CMD8: SEND_EXT_CSD */
#define MMC_SEND_EXT_CSD 8
/* CMD17: READ_SINGLE_BLOCK */
#define MMC_READ_SINGLE_BLOCK 17
/* CMD18: READ_MULTIPLE_BLOCK */
#define MMC_READ_MULTIPLE_BLOCK 18

#define MMC_RSP_R1B 0x3D
#define MMC_RSP_R1_ADTC 0x35

static struct mmc_ioc_cmd ioc;
static unsigned char ext_csd[512];

#define BUF_SIZE 512
static char buf[BUF_SIZE];

static void clear_ioc(void) {
    char *p = (char*)&ioc;
    for (int i = 0; i < (int)sizeof(ioc); i++) p[i] = 0;
}

/* Switch PARTITION_ACCESS in EXT_CSD byte 179
   CMD6 arg: [25:24]=access, [23:16]=index, [15:8]=value, [7:0]=cmd_set
   access=3 (write byte), index=179, value=partition, cmd_set=0
   arg = (3<<24) | (179<<16) | (partition<<8) | 0 */
static long switch_partition(int mmcfd, int partition) {
    clear_ioc();
    ioc.write_flag = 1;
    ioc.opcode = MMC_SWITCH;
    ioc.arg = (3 << 24) | (179 << 16) | (partition << 8);
    ioc.flags = MMC_RSP_R1B;
    ioc.cmd_timeout_ms = 1000;
    return sc3(SYS_ioctl, mmcfd, MMC_IOC_CMD_VAL, (long)&ioc);
}

/* Read a single block from current partition */
static long read_block(int mmcfd, unsigned int lba, char *out) {
    clear_ioc();
    ioc.write_flag = 0;
    ioc.opcode = MMC_READ_SINGLE_BLOCK;
    ioc.arg = lba;
    ioc.flags = MMC_RSP_R1_ADTC;
    ioc.blksz = 512;
    ioc.blocks = 1;
    ioc.data_ptr = (unsigned long long)(unsigned long)out;
    return sc3(SYS_ioctl, mmcfd, MMC_IOC_CMD_VAL, (long)&ioc);
}

void _start(void) {
    sc1(SYS_umask, 0);
    int fd = sc2(SYS_open,(long)"/sys/fs/selinux/enforce",O_WRONLY);
    if(fd>=0){sc3(SYS_write,fd,(long)"0",1);sc1(SYS_close,fd);}

    int log = sc3(SYS_open,(long)"/data/local/tmp/boot_dump.log",O_WRONLY|O_CREAT|O_TRUNC,0666);

    int mmcfd = sc2(SYS_open,(long)"/dev/block/mmcblk0",O_RDWR);
    wstr(log,"open="); wnum(log,mmcfd);
    if (mmcfd < 0) goto done;

    /* Dump boot partition 1 (PARTITION_ACCESS=1) */
    long ret = switch_partition(mmcfd, 1);
    wstr(log,"switch to boot1="); wnum(log,ret);

    if (ret >= 0) {
        int outfd = sc3(SYS_open,(long)"/data/local/tmp/emmc_boot1.bin",O_WRONLY|O_CREAT|O_TRUNC,0666);
        wstr(log,"outfd="); wnum(log,outfd);

        if (outfd >= 0) {
            unsigned int lba;
            unsigned long total = 0;
            /* Boot partition = 4MB = 8192 sectors of 512 bytes */
            for (lba = 0; lba < 8192; lba++) {
                ret = read_block(mmcfd, lba, buf);
                if (ret < 0) {
                    wstr(log,"read err at lba="); wnum(log,lba);
                    wstr(log,"  ret="); wnum(log,ret);
                    break;
                }
                sc3(SYS_write, outfd, (long)buf, 512);
                total += 512;
            }
            sc1(SYS_fsync, outfd);
            sc1(SYS_close, outfd);
            sc2(SYS_chmod,(long)"/data/local/tmp/emmc_boot1.bin",0666);
            wstr(log,"boot1 total="); wnum(log,total);
        }
    }

    /* Dump boot partition 2 (PARTITION_ACCESS=2) */
    ret = switch_partition(mmcfd, 2);
    wstr(log,"switch to boot2="); wnum(log,ret);

    if (ret >= 0) {
        int outfd = sc3(SYS_open,(long)"/data/local/tmp/emmc_boot2.bin",O_WRONLY|O_CREAT|O_TRUNC,0666);
        if (outfd >= 0) {
            unsigned int lba;
            unsigned long total = 0;
            for (lba = 0; lba < 8192; lba++) {
                ret = read_block(mmcfd, lba, buf);
                if (ret < 0) {
                    wstr(log,"read err boot2 lba="); wnum(log,lba);
                    break;
                }
                sc3(SYS_write, outfd, (long)buf, 512);
                total += 512;
            }
            sc1(SYS_fsync, outfd);
            sc1(SYS_close, outfd);
            sc2(SYS_chmod,(long)"/data/local/tmp/emmc_boot2.bin",0666);
            wstr(log,"boot2 total="); wnum(log,total);
        }
    }

    /* CRITICAL: switch back to user data partition (PARTITION_ACCESS=0) */
    ret = switch_partition(mmcfd, 0);
    wstr(log,"switch back to user="); wnum(log,ret);

    sc1(SYS_close, mmcfd);

done:
    sc2(SYS_chmod,(long)"/data/local/tmp/boot_dump.log",0666);
    sc1(SYS_close,log);
    sc1(SYS_exit,0);
    __builtin_unreachable();
}
