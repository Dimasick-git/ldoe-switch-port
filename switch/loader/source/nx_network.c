/* IPv4 guest ABI adapter. No handling of TLS, credentials or tokens. */
#include <stdarg.h>
#include <unistd.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/tcp.h>
#include <poll.h>
extern int debugPrintf(const char*,...);
static uint64_t traffic[4];
static int last_error;
static void record_io(int rx,long n,int e){
 if(n>0)__atomic_fetch_add(traffic+rx,(uint64_t)n,__ATOMIC_RELAXED);
 else if(!n&&rx)__atomic_fetch_add(traffic+2,1,__ATOMIC_RELAXED);
 else if(n<0&&e!=EWOULDBLOCK&&e!=EINTR){
  __atomic_store_n(&last_error,e,__ATOMIC_RELAXED);
  __atomic_fetch_add(traffic+3,1,__ATOMIC_RELAXED);
 }
}
void nx_network_stats(void){
 unsigned long totals[4];
 for(int i=0;i<4;i++)totals[i]=__atomic_load_n(traffic+i,__ATOMIC_RELAXED);
 debugPrintf("[traffic] tx=%lu rx=%lu zero_rx=%lu errors=%lu last=%d\n",
 totals[0],totals[1],totals[2],totals[3],__atomic_load_n(&last_error,__ATOMIC_RELAXED));
}
static int guest_err(int e){
 if(e==EINPROGRESS)return 115;
 if(e==EWOULDBLOCK)return 11;
 if(e==ETIMEDOUT)return 110;
 if(e==ECONNRESET)return 104;
 if(e==ECONNREFUSED)return 111;
 if(e==ENETUNREACH)return 101;
 if(e==EISCONN)return 106;
 return e;
}
static long result(long n){if(n<0)errno=guest_err(errno);return n;}
static int addr(struct sockaddr_in *ip,const void *a,unsigned l){
 if(!a || l<16 || ((const uint8_t*)a)[0]!=2){errno=97;return -1;}
 memcpy(ip,a,16);ip->sin_family=AF_INET;ip->sin_len=16;return 0;
}
static void copyout(void *a,void *len,struct sockaddr_in ip){
 if(!a||!len)return;
 unsigned *l=len;ip.sin_len=2;ip.sin_family=0;
 memcpy(a,&ip,*l<16?*l:16);*l=16;
}
int socket_fake(int d,int t,int p){
 if(d!=2){errno=97;return -1;}
 int s=socket(AF_INET,t&15,p);
 if(s>=0 && (t&2048))fcntl(s,F_SETFL,O_NONBLOCK);
 debugPrintf("[net] socket type=%d fd=%d\n",t,s);
 return result(s);
}
int connect_fake(int s,const void *a,unsigned l){
 struct sockaddr_in ip;if(addr(&ip,a,l))return -1;
 int rc=connect(s,(void*)&ip,16);int e=errno;
 debugPrintf("[net] connect fd=%d port=%d rc=%d err=%d\n",s,ntohs(ip.sin_port),rc,rc?e:0);
 errno=e;return result(rc);
}
int bind_fake(int s,const void *a,unsigned l){
 struct sockaddr_in ip;if(addr(&ip,a,l))return -1;
 return result(bind(s,(void*)&ip,16));
}
int listen_fake(int s,int b){errno=95;return -1;}
int accept_fake(int s,void *a,void *l){errno=95;return -1;}
static int flags(int f){return (f&2?MSG_PEEK:0)|(f&64?MSG_DONTWAIT:0)|(f&256?MSG_WAITALL:0);}
long send_fake(int s,const void *b,size_t l,int f){long n=send(s,b,l,flags(f));int e=errno;record_io(0,n,e);
 static int count;
 if(n>=0 && __atomic_fetch_add(&count,1,__ATOMIC_RELAXED)<24)
   debugPrintf("[net] send fd=%d bytes=%ld\n",s,n);
 errno=e;return result(n);}
long recv_fake(int s,void *b,size_t l,int f){long n=recv(s,b,l,flags(f));int e=errno;record_io(1,n,e);
 static int count;
 if(n>=0 && __atomic_fetch_add(&count,1,__ATOMIC_RELAXED)<24)
   debugPrintf("[net] recv fd=%d bytes=%ld\n",s,n);
 errno=e;return result(n);}
long sendto_fake(int s,const void *b,size_t l,int f,const void *a,unsigned al){
 if(!a)return send_fake(s,b,l,f);
 struct sockaddr_in ip;if(addr(&ip,a,al))return -1;
 long sent=sendto(s,b,l,flags(f),(void*)&ip,16);record_io(0,sent,errno);return result(sent);
}
long recvfrom_fake(int s,void *b,size_t l,int f,void *a,void *al){
 struct sockaddr_in ip={0};socklen_t n=16;
 long r=recvfrom(s,b,l,flags(f),(void*)&ip,&n);
 record_io(1,r,errno);if(r>=0)copyout(a,al,ip);
 return result(r);
}
int shutdown_fake(int s,int how){return result(shutdown(s,how));}
static int opt(int lv,int n){
 if(lv==6 && n==1)return TCP_NODELAY;
 if(lv!=1)return -1;
 switch(n){
 case 2:return SO_REUSEADDR;case 4:return SO_ERROR;case 6:return SO_BROADCAST;
 case 7:return SO_SNDBUF;case 8:return SO_RCVBUF;case 9:return SO_KEEPALIVE;
 case 13:return SO_LINGER;case 20:return SO_RCVTIMEO;case 21:return SO_SNDTIMEO;
 default:return -1;
 }
}
int setsockopt_fake(int s,int lv,int n,const void *v,unsigned l){
 int o=opt(lv,n);if(o<0){errno=92;return -1;}
 return result(setsockopt(s,lv==1?SOL_SOCKET:lv,o,v,l));
}
int getsockopt_fake(int s,int lv,int n,void *v,void *l){
 int o=opt(lv,n);if(o<0){errno=92;return -1;}
 int r=getsockopt(s,lv==1?SOL_SOCKET:lv,o,v,l);
 if(!r&&o==SO_ERROR&&*(unsigned*)l>=4){
  *(int*)v=guest_err(*(int*)v);debugPrintf("[net] socket status fd=%d error=%d\n",s,*(int*)v);
 }
 return result(r);
}
int getsockname_fake(int s,void *a,void *l){
 struct sockaddr_in ip={0};socklen_t n=16;int r=getsockname(s,(void*)&ip,&n);
 if(!r)copyout(a,l,ip);
 return result(r);
}
int getpeername_fake(int s,void *a,void *l){
 struct sockaddr_in ip={0};socklen_t n=16;int r=getpeername(s,(void*)&ip,&n);
 if(!r)copyout(a,l,ip);
 return result(r);
}
void freeaddrinfo_fake(void *p){
 struct addrinfo *a=p;while(a){struct addrinfo *next=a->ai_next;free(a);a=next;}
}
int getaddrinfo_fake(const char *node,const char *svc,const void *hints,void **res){
 if(!res)return -4;
 *res=NULL;
 const struct addrinfo *h=hints;
 struct addrinfo hint={.ai_family=AF_INET},*list=NULL;
 if(h){if(h->ai_family && h->ai_family!=2)return -6;
 hint.ai_socktype=h->ai_socktype;hint.ai_protocol=h->ai_protocol;hint.ai_flags=h->ai_flags&7;}
 int rc=getaddrinfo(node,svc,&hint,&list);
 const char *domain=node?strchr(node,'.'):NULL;
 if(domain && strlen(domain)<64 && strspn(domain,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")==strlen(domain))
  debugPrintf("[net] DNS suffix=%s status=%d\n",domain,rc);
 else debugPrintf("[net] DNS status=%d\n",rc);
 if(rc)return -2;
 struct addrinfo *head=NULL,**tail=&head;
 for(struct addrinfo *a=list;a;a=a->ai_next){
  if(a->ai_family!=AF_INET||!a->ai_addr||a->ai_addrlen<16)continue;
  struct addrinfo *x=calloc(1,sizeof(*x)+16);
  if(!x){freeaddrinfo(list);freeaddrinfo_fake(head);return -10;}
  x->ai_family=2;x->ai_socktype=a->ai_socktype;x->ai_protocol=a->ai_protocol;
  x->ai_addrlen=16;x->ai_addr=(void*)(x+1);
  copyout(x->ai_addr,&x->ai_addrlen,*(struct sockaddr_in*)a->ai_addr);
  *tail=x;tail=&x->ai_next;
 }
 freeaddrinfo(list);*res=head;return head?0:-2;
}
int getnameinfo_fake(const void *a,unsigned al,char *h,unsigned hl,char *s,unsigned sl,int f){
 struct sockaddr_in ip;if(addr(&ip,a,al))return -6;
 return getnameinfo((void*)&ip,16,h,hl,s,sl,NI_NUMERICHOST|NI_NUMERICSERV)?-2:0;
}
int poll_fake(void *fds,unsigned long n,int ms){return result(poll(fds,n,ms));}
int select_fake(int n,void *r,void *w,void *e,void *t){return result(select(n,r,w,e,t));}
int nx_fcntl(int fd,int cmd,...){
 if(cmd==3){int flags=fcntl(fd,F_GETFL);return flags<0?result(-1):((flags&O_NONBLOCK)?2048:0);}
 if(cmd!=4)return 0;
 va_list ap;va_start(ap,cmd);int f=va_arg(ap,int);va_end(ap);
 return result(fcntl(fd,F_SETFL,(f&2048)?O_NONBLOCK:0));
}

/* Bionic arm64 msghdr, not the BSD layout used by Horizon. ENet sends
 * header and payload in one UDP datagram. Never split it across writes. */
typedef struct {void *ptr; size_t size;} NxGuestVec;
typedef struct {
 void *name; unsigned namelen;
 NxGuestVec *vec; size_t count;
 void *control; size_t control_len; int flags;
} NxGuestMsg;
_Static_assert(sizeof(NxGuestMsg)==56,"arm64 msghdr");
static long nx_msg(int fd,NxGuestMsg *m,int f,int rx){
 if(!m || !m->vec || !m->count || m->count>1024){errno=22;return -1;}
 if(!rx && m->control_len){errno=95;return -1;}
 size_t total=0;
 for(size_t i=0;i<m->count;i++){
   if(m->vec[i].size>65535-total){errno=90;return -1;}
   if(!m->vec[i].ptr && m->vec[i].size){errno=14;return -1;}
   total+=m->vec[i].size;
 }
 unsigned char *buf=m->count==1?m->vec[0].ptr:malloc(total?total:1);
 if(total&&!buf){errno=12;return -1;}
 if(!rx && m->count>1){
   size_t off=0;
   for(size_t i=0;i<m->count;i++){
     if(m->vec[i].size)memcpy(buf+off,m->vec[i].ptr,m->vec[i].size);
     off+=m->vec[i].size;
   }
 }
 long n=rx?recvfrom_fake(fd,buf,total,f,m->name,&m->namelen):
           sendto_fake(fd,buf,total,f,m->name,m->namelen);
 int e=errno;
 if(rx && n>=0){
   m->control_len=0;m->flags=0;
   if(m->count>1){
     size_t off=0;
     for(size_t i=0;i<m->count && off<(size_t)n;i++){
       size_t len=m->vec[i].size;
       if(len>n-off)len=n-off;
       if(len)memcpy(m->vec[i].ptr,buf+off,len);
       off+=len;
     }
   }
 }
 if(m->count>1)free(buf);
 static unsigned logs[2];
 if((n>=0||e!=11) && __atomic_fetch_add(&logs[rx],1,__ATOMIC_RELAXED)<10)
   debugPrintf("[udp] %s bytes=%ld errno=%d\n",rx?"rx":"tx",n,n<0?e:0);
 errno=e;return n;
}
long nx_sendmsg(int fd,void *m,int f){return nx_msg(fd,m,f,0);}
long nx_recvmsg(int fd,void *m,int f){return nx_msg(fd,m,f,1);}
int nx_ioctl(int fd,unsigned long req,...){
 if((unsigned)req!=0x5421){errno=25;return -1;}
 va_list va;va_start(va,req);int *v=va_arg(va,int*);va_end(va);
 if(!v){errno=14;return -1;}
 int rc=fcntl(fd,F_SETFL,*v?O_NONBLOCK:0);int e=errno;
 debugPrintf("[udp] nonblocking=%d rc=%d\n",*v,rc);
 errno=e;return result(rc);
}
