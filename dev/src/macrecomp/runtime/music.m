#import <AVFoundation/AVFoundation.h>
#include "macrecomp/music.h"
#include "macrecomp/m68k.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>

// SONG resources 0–15 are named in the original game resource catalog.
// The additional carol is played as part of the Christmas music sequence.
static const char *const tracks[] = {
    "Bad_Info", "Bullet_Train", "Deck the Halls", "Down_Beat",
    "Fall", "Good_Info", "Impend_Responsabilty", "Introduction",
    "Jingle Bells", "Spring", "Summer", "Title_Screen", "Up_Beat",
    "You_Win", "Winter", "You_Loose", "Silent Night"
};
enum { DECK=2, FALL=4, JINGLE=8, SPRING=9, SUMMER=10, WINTER=14, SILENT=16, SONG_COUNT=17 };
static uint32_t driver;
static int modern=1, active_song=-1, loop_mode, call_original;
static int guest_paused, game_paused, native_song;
static AVAudioPlayer *player;
static AVAudioPlayer *prepared[SONG_COUNT];
static NSLock *readyLock;
static dispatch_queue_t playbackQueue;
static atomic_int pendingPlayback;
static int playlist[3], track_count, next_track;

int mr_music_modern(void) { return modern; }

static int trace_music(void) {
    return getenv("MR_MUSIC_TRACE") != NULL;
}

// Keep AVFoundation setup and teardown out of the game event loop. The
// guest can poll its music status in the middle of a moving train frame.
static void release_player(void) {
    AVAudioPlayer *old=player;
    player=nil;
    if(old)dispatch_async(playbackQueue, ^{ [old stop]; });
}

static void stop_native(void) {
    if(player && !pendingPlayback && trace_music())
        fprintf(stderr,"[music] stop at %.2f seconds\n",player.currentTime);
    release_player();
    native_song=0;
    track_count=next_track=0;
}

static int playing_paused(void) {
    return guest_paused || game_paused;
}

static void update_pause(void) {
    if(!player)return;
    const int pause=playing_paused();
    AVAudioPlayer *current=player;
    pendingPlayback++;
    dispatch_async(playbackQueue, ^{
        if(pause)[current pause];
        else if(current.currentTime<current.duration && !current.isPlaying)[current play];
        pendingPlayback--;
    });
}

static AVAudioPlayer *prepare_track(int song) {
    @autoreleasepool {
        NSString *file=[NSString stringWithFormat:@"work/music/%s.m4a",tracks[song]];
        NSURL *url=[NSURL fileURLWithPath:file];
        NSError *error=nil;
        AVAudioPlayer *audio=[[AVAudioPlayer alloc] initWithContentsOfURL:url error:&error];
        if(!audio) {
            fprintf(stderr,"Music: %s: %s\n",tracks[song],error.localizedDescription.UTF8String);
            return nil;
        }
        // Silent, real playback for automated hidden-window tests.
        audio.volume=getenv("MR_TEST_HIDDEN_WINDOW")?0.0f:1.0f;
        audio.numberOfLoops=0;
        return [audio prepareToPlay]?audio:nil;
    }
}

static void prepare_game_music(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        readyLock=[NSLock new];
        playbackQueue=dispatch_queue_create("atrain.music.playback",DISPATCH_QUEUE_SERIAL);
        // The game selects the first seasonal track as soon as the intro
        // ends. Prepare the candidates while the opening music is playing.
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
            const int sequence[]={SPRING,SUMMER,FALL,WINTER,DECK,JINGLE,SILENT};
            for(unsigned k=0;k<sizeof sequence/sizeof sequence[0];k++){
                int song=sequence[k];
                AVAudioPlayer *audio=prepare_track(song);
                [readyLock lock];
                prepared[song]=audio;
                [readyLock unlock];
            }
        });
    });
}

static int play_track(AVAudioPlayer *audio,int song,int paused) {
    if(!paused && ![audio play]) {
        fprintf(stderr,"Music: playback failed for %s\n",tracks[song]);
        return 0;
    }
    if(trace_music())fprintf(stderr,"[music] modern song=%d %s duration=%.3f playing=%d\n",
                            song,tracks[song],audio.duration,audio.isPlaying);
    return 1;
}

static int start_track(int song) {
    if(song<0 || song>=SONG_COUNT)return 0;
    [readyLock lock];
    player=prepared[song];
    prepared[song]=nil;
    [readyLock unlock];
    int paused=playing_paused();
    if(player) {
        AVAudioPlayer *next=player;
        pendingPlayback++;
        dispatch_async(playbackQueue, ^{
            play_track(next,song,paused);
            pendingPlayback--;
        });
        return 1;
    }
    // A request outside the seasonal playlist can still fall back to
    // the original driver if its local audio file cannot be opened.
    player=prepare_track(song);
    if(player && play_track(player,song,paused))return 1;
    release_player();
    return 0;
}

static int begin_native(int song) {
    prepare_game_music();
    stop_native();
    playlist[0]=song;
    track_count=1;
    if(song==DECK || song==JINGLE) {
        playlist[1]=song==DECK?JINGLE:DECK;
        playlist[2]=SILENT;
        track_count=3;
    }
    if(!start_track(playlist[0])) {
        stop_native();
        return 0;
    }
    native_song=1;
    next_track=1;
    return 1;
}

void mr_music_pump(void) {
    if(!player || playing_paused() || pendingPlayback || player.isPlaying)return;
    if(trace_music())fprintf(stderr,"[music] finished %s\n",tracks[playlist[next_track-1]]);
    release_player();
    if(next_track<track_count) {
        if(start_track(playlist[next_track++]))return;
    } else if(loop_mode && track_count) {
        next_track=1;
        if(start_track(playlist[0]))return;
    }
    // Keep ownership of the music command until the guest next stops or
    // starts a song, so its status poll sees a completed song.
    track_count=next_track=0;
}

void mr_music_pause(int paused) {
    game_paused=paused!=0;
    update_pause();
}

void mr_music_shutdown(void) {
    stop_native();
    active_song=-1;
    driver=0;
}

void mr_music_register_driver(uint32_t base) {
    mr_music_shutdown();
    driver=base;
    guest_paused=0;
}

// Invoke only the already verified original driver's public entry. Calls
// from menu actions execute on the guest event thread, between guest calls.
static void original_command(unsigned selector,unsigned value) {
    if(!driver)return;
    M68K saved=M;
    call_original=1;
    SP-=4;
    m68k_w32(SP,value);
    SP-=4;
    m68k_w32(SP,selector);
    m68k_call(driver);
    M=saved;
    call_original=0;
}

void mr_music_choose(int enabled) {
    enabled=enabled!=0;
    if(modern==enabled)return;
    modern=enabled;
    if(trace_music())fprintf(stderr,"[music] mode=%s active=%d\n",modern?"modern":"original",active_song);
    if(!driver || active_song<0)return;

    if(!modern) {
        stop_native();
        original_command(13,loop_mode);
        original_command(0,(unsigned)active_song);
        if(guest_paused)original_command(10,0);
    } else {
        // Release the native game's currently sequenced song before
        // starting the replacement. Its sampled effects remain available.
        original_command(7,0);
        if(!begin_native(active_song)) {
            original_command(13,loop_mode);
            original_command(0,(unsigned)active_song);
            if(guest_paused)original_command(10,0);
        }
    }
}

// Driver entry arguments are two MPW C longs, selector then argument.
// Returning 1 handles the command in the host, without a guest stack frame.
// All other commands, including sample playback and driver setup, execute
// in the original sound driver. The caller still owns its stack arguments.
int mr_music_driver_call(uint32_t address,uint32_t stack) {
    if(!driver || address!=driver || call_original || stack>M.memsize-8)return 0;
    unsigned command=m68k_r32(stack);
    unsigned value=m68k_r32(stack+4);
    switch(command) {
    case 0:
        if(value>=SILENT)return 0;
        active_song=(int)value;
        if(modern && begin_native(active_song)) {
            M.d[0]=0;
            return 1;
        }
        if(trace_music())fprintf(stderr,"[music] original song=%u %s\n",value,tracks[value]);
        return 0;
    case 4:
        if(modern && native_song) {
            mr_music_pump();
            M.d[0]=player?255:0;
            return 1;
        }
        return 0;
    case 5: case 7:
        stop_native();
        active_song=-1;
        if(command==5)loop_mode=0;
        return 0;
    case 8:
        stop_native();
        active_song=-1;
        guest_paused=0;
        return 0;
    case 10: case 11:
        guest_paused=command==10;
        update_pause();
        return 0;
    case 13:
        loop_mode=value!=0;
        return 0;
    default:
        return 0;
    }
}
