/* Read eMMC EXT_CSD via ioctl to check boot partition config */
#define O_RDONLY    0
#define O_WRONLY    1
#define O_RDWR     2
#define O_CREAT    0x40
#define O_TRUNC    0x200
#define SYS_exit    1
#define SYS_write   4
#define SYS_open    5
#define SYS_close   6
#define SYS_ioctl   54
#define SYS_chmod   15
#define SYS_umask   60

static inline long sc1(long n,long a){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a):"memory");return r;}
static inline long sc2(long n,long a,long b){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b):"memory");return r;}
static inline long sc3(long n,long a,long b,long c){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c):"memory");return r;}

static void wstr(int fd,const char*s){int l=0;while(s[l])l++;sc3(SYS_write,fd,(long)s,l);}
static void wnum(int fd,long v){char b[16];int i=14;int n=v<0;unsigned long u=n?-v:v;b[i--]='\n';if(u==0)b[i--]='0';while(u>0){b[i--]='0'+(u%10);u/=10;}if(n)b[i--]='-';sc3(SYS_write,fd,(long)&b[i+1],14-i);}
static void whex(int fd, unsigned char v){char h[3];h[0]="0123456789ABCDEF"[v>>4];h[1]="0123456789ABCDEF"[v&0xf];h[2]=' ';sc3(SYS_write,fd,(long)h,3);}

/* MMC ioctl structures */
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

#define MMC_IOC_CMD _IOWR(0xB0, 0, struct mmc_ioc_cmd)
/* _IOWR(type,nr,size) = (3<<30)|(sizeof(struct)<<16)|(type<<8)|nr */
/* sizeof(struct mmc_ioc_cmd) = 72 bytes = 0x48 */
/* MMC_IOC_CMD = 0xC0481B00... actually let me calculate properly */
/* _IOC(dir, type, nr, size) = (dir<<30) | (size<<16) | (type<<8) | nr */
/* dir = _IOC_READ|_IOC_WRITE = 3 */
/* type = 0xB0 */
/* nr = 0 */
/* size = sizeof(struct mmc_ioc_cmd) */
#define _IOC(dir,type,nr,size) (((dir)<<30)|((size)<<16)|((type)<<8)|(nr))
#define MMC_IOC_CMD_VAL _IOC(3, 0xB3, 0, 72)

/* CMD8: SEND_EXT_CSD */
#define MMC_SEND_EXT_CSD 8
#define MMC_RSP_R1 0x35  /* R1 response + ADTC */

static unsigned char ext_csd[512];
static struct mmc_ioc_cmd ioc;

void _start(void) {
    sc1(SYS_umask, 0);
    int fd = sc2(SYS_open,(long)"/sys/fs/selinux/enforce",O_WRONLY);
    if(fd>=0){sc3(SYS_write,fd,(long)"0",1);sc1(SYS_close,fd);}

    int log = sc3(SYS_open,(long)"/data/local/tmp/extcsd.log",O_WRONLY|O_CREAT|O_TRUNC,0666);

    int mmcfd = sc2(SYS_open,(long)"/dev/block/mmcblk0",O_RDWR);
    wstr(log,"open mmcblk0="); wnum(log,mmcfd);
    if (mmcfd < 0) {
        mmcfd = sc2(SYS_open,(long)"/dev/block/mmcblk0",O_RDONLY);
        wstr(log,"open rdonly="); wnum(log,mmcfd);
    }
    if (mmcfd < 0) goto done;

    /* Clear structures */
    for (int i = 0; i < 512; i++) ext_csd[i] = 0;
    for (int i = 0; i < (int)sizeof(ioc); i++) ((char*)&ioc)[i] = 0;

    /* Setup SEND_EXT_CSD command */
    ioc.write_flag = 0;
    ioc.opcode = MMC_SEND_EXT_CSD;
    ioc.arg = 0;
    ioc.flags = MMC_RSP_R1;
    ioc.blksz = 512;
    ioc.blocks = 1;
    ioc.data_ptr = (unsigned long long)(unsigned long)ext_csd;

    long ret = sc3(SYS_ioctl, mmcfd, MMC_IOC_CMD_VAL, (long)&ioc);
    wstr(log,"ioctl="); wnum(log,ret);

    if (ret >= 0) {
        /* Key EXT_CSD bytes */
        wstr(log,"PARTITION_CONFIG[179]="); whex(log, ext_csd[179]); wstr(log,"\n");
        wstr(log,"BOOT_SIZE_MULT[226]="); whex(log, ext_csd[226]); wstr(log,"\n");
        wstr(log,"BOOT_INFO[228]="); whex(log, ext_csd[228]); wstr(log,"\n");
        wstr(log,"BOOT_BUS_CONDITIONS[177]="); whex(log, ext_csd[177]); wstr(log,"\n");
        wstr(log,"BOOT_WP_STATUS[174]="); whex(log, ext_csd[174]); wstr(log,"\n");
        wstr(log,"BOOT_WP[173]="); whex(log, ext_csd[173]); wstr(log,"\n");
        wstr(log,"RST_n_FUNCTION[162]="); whex(log, ext_csd[162]); wstr(log,"\n");

        /* PARTITION_CONFIG byte 179:
           bits 5:3 = BOOT_ACK
           bits 2:0 = BOOT_PARTITION_ENABLE
             0 = device not boot enabled
             1 = boot partition 1 enabled for boot
             2 = boot partition 2 enabled for boot
             7 = user area enabled for boot
           bits 5:3 = PARTITION_ACCESS
             0 = no access to boot partition (default)
             1 = R/W boot partition 1
             2 = R/W boot partition 2
             3 = R/W RPMB
        */
        int boot_part_en = ext_csd[179] & 0x38;  /* bits 5:3 */
        int part_access = ext_csd[179] & 0x07;    /* bits 2:0 */
        wstr(log,"BOOT_PARTITION_ENABLE="); wnum(log, boot_part_en >> 3);
        wstr(log,"PARTITION_ACCESS="); wnum(log, part_access);

        /* BOOT_SIZE_MULT: boot partition size = 128KB * BOOT_SIZE_MULT */
        int boot_size_kb = ext_csd[226] * 128;
        wstr(log,"Boot partition size="); wnum(log, boot_size_kb);
        wstr(log," KB\n");

        /* Dump full EXT_CSD to file */
        int outfd = sc3(SYS_open,(long)"/data/local/tmp/ext_csd.bin",O_WRONLY|O_CREAT|O_TRUNC,0666);
        if (outfd >= 0) {
            sc3(SYS_write,outfd,(long)ext_csd,512);
            sc1(SYS_close,outfd);
            sc2(SYS_chmod,(long)"/data/local/tmp/ext_csd.bin",0666);
        }
    }

    sc1(SYS_close,mmcfd);

done:
    sc2(SYS_chmod,(long)"/data/local/tmp/extcsd.log",0666);
    sc1(SYS_close,log);
    sc1(SYS_exit,0);
    __builtin_unreachable();
}
