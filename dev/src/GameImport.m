// Offline importer for the fingerprinted Macintosh 1.0 disk set.
#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#include "GameImport.h"
#include "MediaIndex.h"
#include <sys/stat.h>
#include <unistd.h>

static NSURL *root;
enum { DiskSize = 819200 };
extern int show_launcher(void);

static NSURL *at(NSString *name) { return [root URLByAppendingPathComponent:name]; }
const char *game_path(const char *relative) {
    // All callers open the file immediately or copy its name into the file table.
    static char path[PATH_MAX];
    @autoreleasepool {
        NSURL *url = at([@"GameData" stringByAppendingPathComponent:@(relative)]);
        if (![url getFileSystemRepresentation:path maxLength:sizeof path] || strlen(path)>=512) {
            fprintf(stderr,"Game data path too long\n");
            exit(2);
        }
    }
    return path;
}

static NSString *digest(NSData *data) {
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, hash);
    NSMutableString *s = [NSMutableString string];
    for (unsigned i=0;i<sizeof hash;i++) [s appendFormat:@"%02x",hash[i]];
    return s;
}

// Only the signed manifest determines the download URL and the expected bytes.
static NSDictionary *work_manifest(void) {
    NSURL *url=[NSBundle.mainBundle URLForResource:@"Work" withExtension:@"plist"];
    return [NSDictionary dictionaryWithContentsOfURL:url];
}

static BOOL has_work_files(NSURL *dir,NSDictionary *manifest) {
    NSDictionary *files=manifest[@"files"];
    if(!files.count)return NO;
    for(NSString *name in files){
        NSURL *path=[dir URLByAppendingPathComponent:name];
        struct stat st;
        if(lstat(path.fileSystemRepresentation,&st)||!S_ISREG(st.st_mode)||
           st.st_size!=[files[name] longLongValue])return NO;
    }
    return YES;
}

BOOL work_ready(void) {
    NSDictionary *manifest=work_manifest();
    NSURL *receipt=at(@"work/.installed");
    NSString *version=[NSString stringWithContentsOfURL:receipt encoding:NSUTF8StringEncoding error:nil];
    return [version isEqualToString:manifest[@"sha256"]] && has_work_files(at(@"work"),manifest);
}

static BOOL install_work(NSURL *archive,NSString **error) {
    NSDictionary *manifest=work_manifest();
    NSError *issue=nil;
    NSData *bytes=[NSData dataWithContentsOfURL:archive options:NSDataReadingMappedIfSafe error:&issue];
    if(!bytes||bytes.length!=[manifest[@"size"] unsignedLongLongValue]||
       ![digest(bytes) isEqualToString:manifest[@"sha256"]]){
        *error=issue.localizedDescription?:@"work.zip does not match this wrapper.";
        return NO;
    }
    NSFileManager *fm=NSFileManager.defaultManager;
    NSURL *stage=at([@".work-" stringByAppendingString:NSUUID.UUID.UUIDString]);
    if(![fm createDirectoryAtURL:stage withIntermediateDirectories:YES attributes:nil error:&issue]){
        *error=issue.localizedDescription;
        return NO;
    }
    NSURL *unpacked=[stage URLByAppendingPathComponent:@"work"];
    NSURL *destination=at(@"work");
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:@"/usr/bin/ditto"];
    task.arguments=@[@"-x",@"-k",archive.path,stage.path];
    task.standardOutput=task.standardError=NSFileHandle.fileHandleWithNullDevice;
    BOOL ok=[task launchAndReturnError:&issue];
    if(ok){
        [task waitUntilExit];
        ok=task.terminationStatus==0 && has_work_files(unpacked,manifest);
    }
    if(ok){
        NSURL *receipt=[unpacked URLByAppendingPathComponent:@".installed"];
        ok=[manifest[@"sha256"] writeToURL:receipt atomically:YES encoding:NSUTF8StringEncoding error:&issue];
    }
    if(ok){
        // Publish the fully extracted directory in one operation. An interrupted
        // download or unpack must leave the previous installation usable.
        int flags=[fm fileExistsAtPath:destination.path]?RENAME_SWAP:RENAME_EXCL;
        ok=renamex_np(unpacked.fileSystemRepresentation,destination.fileSystemRepresentation,flags)==0;
        if(!ok)issue=[NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
    }
    [fm removeItemAtURL:stage error:nil];
    if(!ok)*error=issue.localizedDescription?:@"Could not unpack work.zip.";
    return ok;
}

NSURLSessionDownloadTask *download_work(void (^done)(NSString *error)) {
    NSURL *url=[NSURL URLWithString:work_manifest()[@"url"]];
    if(!url){
        done(@"Missing work.zip manifest.");
        return nil;
    }
    NSURLSessionConfiguration *config=NSURLSessionConfiguration.ephemeralSessionConfiguration;
    config.timeoutIntervalForRequest=60;
    config.timeoutIntervalForResource=600;
    NSURLSession *session=[NSURLSession sessionWithConfiguration:config];
    NSURLSessionDownloadTask *task=[session downloadTaskWithURL:url
        completionHandler:^(NSURL *file,NSURLResponse *response,NSError *issue){
            NSString *error=issue.localizedDescription;
            if(!error){
                NSInteger status=[(NSHTTPURLResponse *)response statusCode];
                if(status!=200)error=[NSString stringWithFormat:@"GitHub HTTP %ld",(long)status];
                else if(!install_work(file,&error)&&work_ready())error=nil;
            }
            done(error);
        }];
    [task resume];
    [session finishTasksAndInvalidate];
    return task;
}

static BOOL ensure_work(NSString **error) {
    if(work_ready())return YES;
    dispatch_semaphore_t finished=dispatch_semaphore_create(0);
    __block NSString *failure=nil;
    download_work(^(NSString *message){
        failure=message;
        dispatch_semaphore_signal(finished);
    });
    dispatch_semaphore_wait(finished,DISPATCH_TIME_FOREVER);
    *error=failure;
    return failure==nil;
}

// Read only one named member through a pipe. Never extract paths from a ZIP.
// Cap the output even for duplicate entries and do not prompt for passwords.
static NSData *member(NSURL *zip,NSString *name,NSUInteger maximum) {
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:@"/usr/bin/unzip"];
    task.arguments=@[@"-p",zip.path,name];
    task.environment=@{@"LC_ALL":@"C"};
    task.standardInput=task.standardError=NSFileHandle.fileHandleWithNullDevice;
    NSPipe *pipe=[NSPipe pipe];
    task.standardOutput=pipe;
    if (![task launchAndReturnError:nil]) return nil;
    NSData *data=[pipe.fileHandleForReading readDataOfLength:maximum+1];
    [pipe.fileHandleForReading closeFile];
    if (data.length>maximum && task.running) [task terminate];
    [task waitUntilExit];
    return !task.terminationStatus && data.length<=maximum ? data : nil;
}

static NSData *regular(NSURL *file) {
    struct stat s;
    if(lstat(file.fileSystemRepresentation,&s) || !S_ISREG(s.st_mode) || s.st_size!=DiskSize) return nil;
    return [NSData dataWithContentsOfURL:file];
}

static NSArray<NSData *> *read_disks(NSURL *url,NSString **error) {
    NSMutableArray *data=[NSMutableArray array];
    NSNumber *dir=nil;
    [url getResourceValue:&dir forKey:NSURLIsDirectoryKey error:nil];
    BOOL zipped=!dir.boolValue && [url.pathExtension.lowercaseString isEqual:@"zip"];
    if (!dir.boolValue && [url.pathExtension.lowercaseString isEqual:@"dsk"])
        url=url.URLByDeletingLastPathComponent;
    for (int i=0;i<3;i++) {
        NSString *name=@(disks[i].name);
        NSData *bytes=zipped ? member(url,name,DiskSize) : regular([url URLByAppendingPathComponent:name]);
        if (bytes.length!=DiskSize || ![digest(bytes) isEqual:@(disks[i].sha)]) {
            *error=[NSString stringWithFormat:@"%@ is missing or does not match the supported Macintosh disk.",name];
            return nil;
        }
        [data addObject:bytes];
    }
    return data;
}

static BOOL store_file(NSURL *url,NSData *data,NSString **error) {
    NSError *issue=nil;
    NSFileManager *fm=NSFileManager.defaultManager;
    if (![fm createDirectoryAtURL:url.URLByDeletingLastPathComponent withIntermediateDirectories:YES
                        attributes:@{NSFilePosixPermissions:@0700} error:&issue] ||
        ![data writeToURL:url options:NSDataWritingAtomic error:&issue]) {
        *error=issue.localizedDescription;
        return NO;
    }
    return YES;
}

// Optional manuals are copied only from the user's own verified media.
static void import_manuals(NSURL *source){
    const NSUInteger maximum=64u*1024u*1024u;
    BOOL zipped=[source.pathExtension.lowercaseString isEqual:@"zip"];
    if(!zipped&&[source.pathExtension.lowercaseString isEqual:@"dsk"])
        source=source.URLByDeletingLastPathComponent;
    for(NSString *name in @[@"AT_Manual.pdf",@"CS_Manual.pdf",@"AT_Addendum.pdf",@"CS_Addendum.pdf"]){
        NSURL *dest=at([@"Manuals" stringByAppendingPathComponent:name]);
        if([NSFileManager.defaultManager fileExistsAtPath:dest.path])continue;
        NSString *relative=[@"docs" stringByAppendingPathComponent:name];
        NSData *bytes=nil;
        if(zipped)bytes=member(source,relative,maximum);
        else{
            NSURL *file=[source URLByAppendingPathComponent:relative];
            struct stat statbuf;
            if(!lstat(file.fileSystemRepresentation,&statbuf)&&S_ISREG(statbuf.st_mode)&&
               statbuf.st_size>0&&(NSUInteger)statbuf.st_size<=maximum)
                bytes=[NSData dataWithContentsOfURL:file];
        }
        if(bytes.length<5||memcmp(bytes.bytes,"%PDF-",5)!=0)continue;
        NSString *error=nil;
        if(!store_file(dest,bytes,&error))fprintf(stderr,"Optional manual %s: %s\n",name.UTF8String,error.UTF8String);
    }
}

static NSURL *disk_folder(void) { return at(@"Disks"); }
BOOL disks_ready(NSString **error) { return read_disks(disk_folder(),error)!=nil; }
BOOL import_disks(NSURL *source,NSString **error) {
    NSArray *data=read_disks(source,error);
    if (!data) return NO; // no partial imports on validation failure
    for(int i=0;i<3;i++) {
        NSURL *dst=[disk_folder() URLByAppendingPathComponent:@(disks[i].name)];
        if (![regular(dst) isEqual:data[i]] && !store_file(dst,data[i],error)) return NO;
    }
    if(!disks_ready(error))return NO;
    import_manuals(source);
    return YES;
}

// All offsets below come from the build-time index of the exact signed-off
// disk hashes. Read from the same immutable bytes we just fingerprinted.
static NSData *slice(NSData *data,Extent range) {
    return [data subdataWithRange:NSMakeRange(range.off,range.len)];
}
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (unsigned)p[2]<<8 | p[3];
}
static void put32(uint8_t *p,uint32_t v) {
    p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v;
}
static void put16(uint8_t *p,unsigned v) { p[0]=v>>8; p[1]=v; }

// MPW far segments carry two delta-coded relocation streams. Retain the
// runtime's four-byte prefix and drop the resource headers and fixup lists.
static NSData *relocate(NSData *raw,int id) {
    if (!id) return raw;
    const uint8_t *src=raw.bytes;
    BOOL far=src[0]==255 && src[1]==255;
    unsigned start=far?40:4, end=(unsigned)raw.length;
    unsigned tables[]={far?get32(src+20):0,far?get32(src+28):0};
    for(int t=0;t<2;t++) if(tables[t]) end=MIN(end,tables[t]);
    if(end<start) return nil;
    NSMutableData *out=[NSMutableData dataWithLength:end-start+4];
    uint8_t *base=out.mutableBytes;
    memcpy(base+4,src+start,end-start);
    for(int t=0;t<2;t++) {
        if(!tables[t])continue;
        unsigned pos=tables[t],site=0;
        for(;;) {
            if(pos>=raw.length)return nil;
            unsigned delta=src[pos++];
            if(!delta) {
                if(pos>=raw.length)return nil;
                if(!src[pos])break;
                if(pos+4>raw.length || !(src[pos]&128))return nil;
                delta=get32(src+pos)&0x7fffffff; pos+=4;
            } else if(delta&128) {
                if(pos>=raw.length)return nil;
                delta=((delta&127)<<8)|src[pos++];
            }
            if(delta>(end-site)/2)return nil;
            site+=delta*2;
            if(site<start || site+4>end)return nil;
            uint8_t *ptr=base+4+(site-start);
            put32(ptr,get32(ptr)+(t?0x200000+id*0x40000:0x100000));
        }
    }
    return out;
}

// The editor stores map high and low planes separately. All other
// compressed blocks end at the end of their resource, including AB padding.
static BOOL expand(NSData *data,unsigned *pos,uint8_t *out,unsigned count,unsigned step,BOOL plane) {
    const uint8_t *p=data.bytes;
    for(unsigned i=0;i<count;) {
        if (*pos>=data.length)return NO;
        uint8_t value=p[(*pos)++];
        unsigned run=1;
        if ((plane ? count-i>2 : *pos+1<data.length) && *pos+1<data.length && p[*pos]==value) {
            run=p[*pos+1] ?: 256;
            *pos+=2;
        }
        if(run>count-i)return NO;
        for(unsigned j=0;j<run;j++)out[(i++)*step]=value;
    }
    return YES;
}

static NSData *scenario(NSData *fork,int which) {
    static const char *names[]={"MPms","MTms","ABms","ACms","ARms","CKms","PTms","STms","TRms","SAms","FCms"};
    static const unsigned size[]={14336,7168,7680,7168,3584,1792,8192,4352,648,7040,120};
    enum { count=11, refs=2+8*count, mapSize=28+refs+12*count };
    uint8_t map[mapSize]={0};
    put16(map+24,28); put16(map+26,mapSize); put16(map+28,count-1);
    NSMutableData *doc=[NSMutableData dataWithLength:256];
    for(int i=0;i<count;i++) {
        NSData *src=slice(fork,templates[which==6?0:which][i]);
        NSMutableData *chunk=[NSMutableData dataWithLength:size[i]];
        uint8_t *dst=chunk.mutableBytes;
        unsigned pos=0;
        if(which==6 && i!=9) {
            // New landscape: two grass variants, no track, buildings or vehicles.
            if(i==0)for(unsigned j=0;j<7168;j++)dst[2*j+1]=(j*2654435761u)>>31;
        }else if(i==10) {
            if(src.length!=size[i])return nil;
            memcpy(dst,src.bytes,src.length);
        }else {
            if(i==0) {
                if(!expand(src,&pos,dst,7168,2,YES)||!expand(src,&pos,dst+1,7168,2,YES))return nil;
            }else if(!expand(src,&pos,dst,size[i],1,NO))return nil;
            if(pos!=src.length)return nil;
            if(which==6) {
                // Preserve market tables, reset the blank town's initial finances.
                put32(dst,100000); put32(dst+20,628040); put32(dst+28,3001);
            }
        }
        uint8_t *type=map+30+i*8,*ref=map+28+refs+i*12;
        memcpy(type,names[i],4); put16(type+6,refs+12*i); put16(ref+2,0xffff);
        put32(ref+4,(uint32_t)doc.length-256);
        unsigned len=i==2?7168:size[i];
        uint8_t length[4];put32(length,len);
        [doc appendBytes:length length:4];[doc appendBytes:dst length:len];
    }
    uint8_t *header=doc.mutableBytes;
    put32(header,256);put32(header+4,(uint32_t)doc.length);
    put32(header+8,(uint32_t)doc.length-256);put32(header+12,mapSize);
    [doc appendBytes:map length:mapSize];
    return doc;
}

static BOOL cache(NSString *name,NSData *data,NSString **error) {
    if(!data){*error=[@"Could not reconstruct " stringByAppendingString:name];return NO;}
    NSURL *file=[at(@"GameData") URLByAppendingPathComponent:name];
    if([[NSData dataWithContentsOfURL:file] isEqual:data])return YES;
    return store_file(file,data,error);
}

static BOOL prepare(NSString **error) {
    NSArray *data=read_disks(disk_folder(),error);
    if(!data)return NO;
    for(int i=0;i<4;i++) {
        NSData *fork=slice(data[forks[i].disk],forks[i].span);
        if(!cache(@(forks[i].file),fork,error))return NO;
        if(i!=0 && i!=3)continue;
        NSString *dir=i?@"work/atcs/reloc":@"work/atrain-relocated";
        for(int j=0;j<=10;j++) {
            NSData *segment=slice(fork,segmentsOnDisk[i!=0][j]);
            NSString *file=[NSString stringWithFormat:@"%@/CODE_%d.bin",dir,j];
            if(!cache(file,relocate(segment,j),error))return NO;
        }
        if(i)for(int j=0;j<7;j++) {
            NSString *file=[NSString stringWithFormat:@"work/atcs/Examples/Example_%d.atrain",j+1];
            if(!cache(file,scenario(fork,j),error))return NO;
        }
    }
    return YES;
}

void wrapper_start(int argc,char **argv,int editor) {
    @autoreleasepool {
        NSString *custom=NSProcessInfo.processInfo.environment[@"ATRAIN_DATA_ROOT"];
        NSURL *support=[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject;
        root=custom.length?[NSURL fileURLWithPath:custom isDirectory:YES].absoluteURL:
             [support URLByAppendingPathComponent:@"A-Train III" isDirectory:YES];
        NSString *cmd=argc>1?@(argv[1]):@"";
        NSString *error=nil;
        if([cmd isEqual:@"--install-work"]) {
            if(argc!=3){fprintf(stderr,"Usage: --install-work <work.zip>\n");exit(2);}
            NSURL *source=[NSURL fileURLWithPath:@(argv[2])].absoluteURL;
            if(!install_work(source,&error)){fprintf(stderr,"%s\n",error.UTF8String);exit(2);}
            puts("Installed work.zip.");
            exit(0);
        }
        BOOL launcher=!editor && (!cmd.length || [cmd hasPrefix:@"-psn_"] || [cmd isEqual:@"--setup"]);
        if(!launcher && !ensure_work(&error)){
            fprintf(stderr,"work.zip: %s\n",error.UTF8String);
            exit(2);
        }
        if([cmd isEqual:@"--download-work"]){puts("work.zip ready.");exit(0);}
        if([cmd isEqual:@"--import"]) {
            if(argc!=3){fprintf(stderr,"Usage: --import <a-train.zip or disk directory>\n");exit(2);}
            NSURL *source=[NSURL fileURLWithPath:@(argv[2])].absoluteURL;
            if(!import_disks(source,&error)) {fprintf(stderr,"%s\n",error.UTF8String);exit(2);}
        }
        if(launcher) {
            int choice=show_launcher();
            if(!choice)exit(0);
            NSURL *bin=NSBundle.mainBundle.executableURL;
            if(choice==2)bin=[bin.URLByDeletingLastPathComponent URLByAppendingPathComponent:@"A-Train Construction Set"];
            execl(bin.fileSystemRepresentation,bin.fileSystemRepresentation,"--play",NULL);
            perror("Launch");exit(2);
        }
        if(!prepare(&error)) {fprintf(stderr,"%s\n",error.UTF8String);exit(2);}
        // The native runtime reads work/ relative to the application data root.
        // Imported Macintosh files continue to use absolute GameData paths.
        if(chdir(root.fileSystemRepresentation)){perror("Application Support");exit(2);}
        if([cmd isEqual:@"--check"] || [cmd isEqual:@"--import"]) {
            puts("3 verified disks, 4 resource forks, 22 CODE resources, 7 editor maps ready.");
            exit(0);
        }
    }
}
