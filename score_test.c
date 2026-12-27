/* Real scratch-file fault injection of the same SCOREIO.H used on both
 * 8086 targets. Compile again with HS_INI to exercise the Win16 reader.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static char path[80];
static int prefix=-1, denied, readbad, readlimit, closebad, seekbad, writebad, writes;
static int hs_open(int writing)
{
    int fd;
    if(writing&&denied)return -1;
    fd=open(path,writing?O_RDWR:O_RDONLY);
    if(fd<0&&errno==ENOENT) {
        if(!writing)return -2;
        fd=open(path,O_RDWR|O_CREAT|O_EXCL,0600);
    }
    return fd;
}
static int hs_read(int fd,char *s,unsigned n)
{
    if(readbad)return -1;
    if(readlimit&&n>(unsigned)readlimit)n=readlimit;
    return read(fd,s,n);
}
static int hs_write(int fd,const char *s,unsigned n)
{
    ++writes;
    if(writebad){errno=ENOSPC;return -1;}
    if(prefix>=0&&n>(unsigned)prefix)n=prefix;
    return write(fd,s,n);
}
static long hs_end(int fd){return seekbad?-1:lseek(fd,0L,SEEK_END);}
static int hs_close(int fd,int writing)
{
    int ok=close(fd)==0;
    return ok&&!(writing&&closebad);
}
#include "windows/SCOREIO.H"

#ifdef HS_INI
static const char legacy[]="[Royal Pinball]\r\n  hIgH = 123456\r\n";
#else
static const char legacy[]="123456\n";
#endif

static int checks;
static void seed(const char *s)
{
    int fd;
    unlink(path);
    if(!s)return;
    fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    assert(fd>=0&&write(fd,s,strlen(s))==(int)strlen(s)&&!close(fd));
}
static void same(long expected)
{
    long high=-7;
    assert(hs_load(&high)&&high==expected);
    ++checks;
}
static void save(long v,int expected)
{
    long high=v;
    assert(hs_save(&high)==expected);
    assert(high>=v);
    ++checks;
}
static void old_prefix(const char *old)
{
    char buf[128];
    int fd,n;
    if(!old)return;
    fd=open(path,O_RDONLY);
    assert(fd>=0);
    n=read(fd,buf,sizeof buf);
    assert(n>=(int)strlen(old)&&!memcmp(buf,old,strlen(old))&&!close(fd));
    ++checks;
}
int main(void)
{
    int x,y,initial,fd,i,n,prior;
    long old,value;
    char buf[64];
    strcpy(path,"/tmp/wonder-score-XXXXXX");
    fd=mkstemp(path);
    assert(fd>=0&&!close(fd));

    /* Every single prefix and every pair of prefixes before retrying,
       with both a legacy score and a genuinely missing file. */
    for(initial=0;initial<=1;++initial) {
        old=initial?123456L:0;
        for(x=0;x<HS_RECORD;++x)for(y=0;y<HS_RECORD;++y) {
            seed(initial?legacy:NULL);
            prefix=x;save(200000L,0);same(old);
            prefix=y;save(200000L,0);same(old);
            old_prefix(initial?legacy:NULL);
            prefix=-1;save(200000L,1);same(200000L);
            old_prefix(initial?legacy:NULL);
            prior=writes; save(199000L,1);assert(writes==prior);
            prefix=x;save(300000L,0);same(200000L);
            prefix=-1;save(300000L,1);same(300000L);
            old_prefix(initial?legacy:NULL);
        }
    }
    seed(legacy);denied=1;prior=writes;
    save(200000L,0);same(123456L);assert(writes==prior);old_prefix(legacy);
    save(100000L,1);assert(writes==prior);denied=0;
    seekbad=1;save(200000L,0);same(123456L);assert(writes==prior);seekbad=0;
    readbad=1;value=77;assert(!hs_load(&value)&&value==77);save(200000L,0);
    assert(writes==prior);readbad=0;
    writebad=1;save(200000L,0);same(123456L);old_prefix(legacy);writebad=0;
    closebad=1;save(200000L,0);same(200000L);closebad=0;
    prior=writes;save(200000L,1);assert(writes==prior);old_prefix(legacy);

    /* Malformed/split/overflow records aren't committed. Max is selected,
       and the parser is independent of how read() divides the byte stream. */
    seed("\n;@00000100!\n;@00000200\n;@99999999!\n;@00000199!\n;@00000150!\n;@00000300!!\n;@0000x999!\n;@00000002!");
    for(readlimit=1;readlimit<=64;++readlimit)same(199);
    readlimit=0;
    seed(";@00000999!");same(0);
    seed("\n;@99999990!");same(99999990L);
    value=99999991L;assert(!hs_save(&value));
#ifdef HS_INI
    seed("[Royal Pinball]\r\n\tHigh=99999999\r\nhigh = 475\r\nHigh=900\r\n");same(475);
    seed("HIGH=99999999");same(99999990L);
#else
    seed("000123456789\n");same(12345L);
    seed("99999999");same(99999990L);
#endif
    /* At the bounded log limit fail without overwriting even one byte. */
    seed(legacy);
    fd=open(path,O_WRONLY|O_APPEND);assert(fd>=0);
    n=(int)strlen(legacy);
    memset(buf,'x',sizeof buf);
    while(n<HS_LIMIT-11) {
        i=HS_LIMIT-11-n>(int)sizeof buf?(int)sizeof buf:HS_LIMIT-11-n;
        assert(write(fd,buf,i)==i);n+=i;
    }
    assert(!close(fd));prior=writes;
    save(200000L,0);same(123456L);assert(writes==prior);old_prefix(legacy);
    unlink(path);
    printf("score %s: %d checks, %d short-write prefix pairs, actual scratch file reads/writes PASS\n",
#ifdef HS_INI
           "INI",
#else
           "text",
#endif
           checks,2*HS_RECORD*HS_RECORD);
    return 0;
}
