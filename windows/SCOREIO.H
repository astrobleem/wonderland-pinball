/* Shared, bounded high-score persistence for the native and Win16 games.
 * The platform adapters below this interface use ordinary file handles.
 * A record is LF, semicolon, @, eight digits, !. Only the final ! commits
 * it; the next attempt begins with LF, so a short write cannot be joined
 * to its retry. The leading legacy contents are never overwritten.
 */
#ifndef WL_SCOREIO_H
#define WL_SCOREIO_H
#define HS_MISSING (-2)
#define HS_RECORD 12
#define HS_MAX 99999990L
#define HS_LIMIT 65536L

/* hs_open(writing): ordinary handle, -1 on error, HS_MISSING only on
 * a confirmed absent file for reading. hs_close returns true on success.
 * hs_read/hs_write return the actual byte count or a negative error.
 * hs_end returns the position at EOF, or a negative error.
 */
static int hs_digits(const char *s,int n,long *value)
{
    int i;
    long v=0;
    for(i=0;i<n&&i<8&&s[i]>='0'&&s[i]<='9';++i)
        v=v*10+(s[i]-'0');
    *value=v;
    return i;
}

static void hs_line(const char *s,int n,int first,int *legacy,long *high)
{
    long v;
    int i;
    /* A record must start after a newline, and be complete at the next
       newline OR at EOF. A suffix with only some digits never counts. */
    if(!first && n==HS_RECORD-1 && s[0]==';' && s[1]=='@' &&
       s[10]=='!' && hs_digits(s+2,8,&v)==8 && v<=HS_MAX) {
        if(v>*high)*high=v;
        return;
    }
    if(*legacy)return;
#ifdef HS_INI
    /* Preserve original case-insensitive High= and space handling. */
    i=0;
    while(i<n&&s[i]==' ')++i;
    if(n-i<4 || (s[i]|32)!='h' || (s[i+1]|32)!='i' ||
       (s[i+2]|32)!='g' || (s[i+3]|32)!='h')return;
    i+=4;
    while(i<n&&s[i]==' ')++i;
    if(i==n||s[i++]!='=')return;
    while(i<n&&s[i]==' ')++i;
#else
    if(!first)return;
    i=0;
#endif
    hs_digits(s+i,n-i,&v);
    if(v>HS_MAX)v=HS_MAX;
    if(v>*high)*high=v;
    *legacy=1;
}

static int hs_scan(int fd,long *value,long *length)
{
    char buf[64],line[96];
    int n,i,used=0,first=1,legacy=0;
    long high=0,total=0;
    /* Constant memory even for thousands of high scores. The maximum
       log size permits over 5,000 records; refuse further writes rather
       than destructively compact or overwrite a record to make room. */
    while((n=hs_read(fd,buf,sizeof buf))>0) {
        if(n>(int)sizeof buf||total>HS_LIMIT-n)return 0;
        total+=n;
        for(i=0;i<n;++i) {
            if(buf[i]=='\n') {
                hs_line(line,used,first,&legacy,&high);
                used=0;first=0;
            } else if(used<(int)sizeof line)line[used++]=buf[i];
        }
    }
    if(n<0)return 0;
    hs_line(line,used,first,&legacy,&high);
    *value=high;*length=total;
    return 1;
}

static int hs_load(long *value)
{
    long v,length;
    int fd=hs_open(0),ok;
    if(fd==HS_MISSING){*value=0;return 1;}
    if(fd<0)return 0;
    ok=hs_scan(fd,&v,&length);
    if(!hs_close(fd,0))ok=0;
    if(ok)*value=v;
    return ok;
}

static int hs_save(long *value)
{
    char rec[HS_RECORD];
    long old,length,v=*value;
    int fd,i,ok;
    if(v<0||v>HS_MAX||!hs_load(&old))return 0;
    if(old>=v){*value=old;return 1;}
    fd=hs_open(1);
    if(fd<0)return 0;
    /* Re-read through the writable handle before appending. If the
       score grew since the read-only check, retain the greater value. */
    ok=hs_scan(fd,&old,&length);
    if(ok&&old<v) {
        ok=length<=HS_LIMIT-HS_RECORD&&hs_end(fd)==length;
        if(ok) {
            rec[0]='\n';rec[1]=';';rec[2]='@';rec[11]='!';
            for(i=10;i>=3;--i){rec[i]=(char)('0'+v%10);v/=10;}
            ok=hs_write(fd,rec,sizeof rec)==sizeof rec;
        }
    }
    if(!hs_close(fd,1))ok=0;
    if(ok&&old>*value)*value=old;
    return ok;
}
#endif
