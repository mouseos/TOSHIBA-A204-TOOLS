/* Mount efivarfs and write OsIndications directly */
#define O_WRONLY 1
#define O_CREAT 0x40
#define O_TRUNC 0x200
#define O_RDONLY 0
#define SYS_exit 1
#define SYS_read 3
#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_chmod 15
#define SYS_umask 60
#define SYS_mount 21

static inline long sc1(long n,long a){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a):"memory");return r;}
static inline long sc2(long n,long a,long b){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b):"memory");return r;}
static inline long sc3(long n,long a,long b,long c){long r;asm volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c):"memory");return r;}
static inline long sc5(long n,long a,long b,long c,long d,long e){long r;asm volatile("push %%ebp\n\tmov %6,%%ebp\n\tint $0x80\n\tpop %%ebp":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c),"S"(d),"D"(e):"memory");return r;}

static void wstr(int fd,const char*s){int l=0;while(s[l])l++;sc3(SYS_write,fd,(long)s,l);}
static void wnum(int fd,long v){char b[16];int i=14;int n=v<0;unsigned long u=n?-v:v;b[i--]='\n';if(u==0)b[i--]='0';while(u>0){b[i--]='0'+(u%10);u/=10;}if(n)b[i--]='-';sc3(SYS_write,fd,(long)&b[i+1],14-i);}

void _start(void) {
    sc1(SYS_umask, 0);
    int fd=sc2(SYS_open,(long)"/sys/fs/selinux/enforce",O_WRONLY);
    if(fd>=0){sc3(SYS_write,fd,(long)"0",1);sc1(SYS_close,fd);}

    int log=sc3(SYS_open,(long)"/data/local/tmp/fwui4.log",O_WRONLY|O_CREAT|O_TRUNC,0666);

    /* Mount efivarfs */
    long mr=sc5(SYS_mount,
        (long)"efivarfs",
        (long)"/sys/firmware/efi/efivars",
        (long)"efivarfs",
        0,  /* flags: MS_NONE */
        0); /* data: NULL */
    wstr(log,"mount="); wnum(log,mr);

    /* Write OsIndications via efivarfs */
    /* Format: [attributes(4)] [data(8)] = 12 bytes total */
    char val[12]={0x07,0,0,0, 0x01,0,0,0, 0,0,0,0};

    int wf=sc2(SYS_open,
        (long)"/sys/firmware/efi/efivars/OsIndications-8be4df61-93ca-11d2-aa0d-00e098032b8c",
        O_WRONLY|O_CREAT|O_TRUNC);
    wstr(log,"open efivar="); wnum(log,wf);
    if(wf>=0){
        int w=sc3(SYS_write,wf,(long)val,12);
        wstr(log,"written="); wnum(log,w);
        sc1(SYS_close,wf);
    }

    /* Also try the old interface: write raw data to existing var's data file */
    /* After del_var (previous run), it might be gone. Try re-creating via old interface too. */
    char rawval[8]={0x01,0,0,0,0,0,0,0};
    int of=sc2(SYS_open,
        (long)"/sys/firmware/efi/vars/OsIndications-8be4df61-93ca-11d2-aa0d-00e098032b8c/raw_var",
        O_WRONLY);
    wstr(log,"raw_var="); wnum(log,of);
    if(of>=0){
        /* raw_var interface: same struct as new_var but for existing vars */
        sc1(SYS_close,of);
    }

    /* Verify: try reading back from efivarfs */
    int rf=sc2(SYS_open,
        (long)"/sys/firmware/efi/efivars/OsIndications-8be4df61-93ca-11d2-aa0d-00e098032b8c",
        O_RDONLY);
    wstr(log,"verify fd="); wnum(log,rf);
    if(rf>=0){
        char buf[16];
        int n=sc3(SYS_read,rf,(long)buf,16);
        wstr(log,"read="); wnum(log,n);
        if(n>4){
            wstr(log,"attrs=");
            for(int i=0;i<4;i++){char h[3];h[0]="0123456789abcdef"[((unsigned char)buf[i])>>4];h[1]="0123456789abcdef"[((unsigned char)buf[i])&0xf];h[2]=' ';sc3(SYS_write,log,(long)h,3);}
            sc3(SYS_write,log,(long)"\n",1);
            wstr(log,"data=");
            for(int i=4;i<n;i++){char h[3];h[0]="0123456789abcdef"[((unsigned char)buf[i])>>4];h[1]="0123456789abcdef"[((unsigned char)buf[i])&0xf];h[2]=' ';sc3(SYS_write,log,(long)h,3);}
            sc3(SYS_write,log,(long)"\n",1);
        }
        sc1(SYS_close,rf);
    }

    wstr(log,"Done. adb reboot to enter BIOS.\n");
    sc2(SYS_chmod,(long)"/data/local/tmp/fwui4.log",0666);
    sc1(SYS_close,log);
    sc1(SYS_exit,0);
    __builtin_unreachable();
}
