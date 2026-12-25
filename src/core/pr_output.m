#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import "pr_output.h"

static AudioUnit unit;
static bool running;

static OSStatus render(void *ref, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *ts,
                       UInt32 bus, UInt32 frames, AudioBufferList *io) {
    (void)flags; (void)ts; (void)bus;
    pr_engine_pull((pr_engine *)ref, (int16_t *)io->mBuffers[0].mData, frames);
    return noErr;
}

int pr_output_start(pr_engine *engine, double rate) {
    @autoreleasepool {
        pr_output_stop();
        AVAudioSession *s = [AVAudioSession sharedInstance];
        NSError *err = nil;
        if (![s setCategory:AVAudioSessionCategoryPlayback error:&err]) NSLog(@"PR category: %@", err);
        [s setPreferredSampleRate:rate error:nil];
        [s setPreferredIOBufferDuration:2048 / rate error:nil];
        if (![s setActive:YES error:&err]) { NSLog(@"PR activate: %@", err); return (int)err.code ?: -1; }

        AudioComponentDescription d = { kAudioUnitType_Output, kAudioUnitSubType_RemoteIO, kAudioUnitManufacturer_Apple, 0, 0 };
        AudioComponent c = AudioComponentFindNext(NULL, &d);
        OSStatus e = c ? AudioComponentInstanceNew(c, &unit) : -1;
        if (e) return e;
        AudioStreamBasicDescription f = {
            .mSampleRate = rate, .mFormatID = kAudioFormatLinearPCM,
            .mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked,
            .mBytesPerPacket = 4, .mFramesPerPacket = 1, .mBytesPerFrame = 4,
            .mChannelsPerFrame = 2, .mBitsPerChannel = 16 };
        AURenderCallbackStruct cb = { render, engine };
        UInt32 max = 4096;                       // needed for playback with the screen locked
        e = AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
        if (!e) e = AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
        if (!e) e = AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &max, sizeof max);
        if (!e) e = AudioUnitInitialize(unit);
        if (!e) e = AudioOutputUnitStart(unit);
        if (e) { NSLog(@"PR output failed: %d", (int)e); AudioComponentInstanceDispose(unit); unit = NULL; return e; }
        running = true;
        return 0;
    }
}

void pr_output_stop(void) {
    if (!unit) return;
    AudioOutputUnitStop(unit);
    AudioUnitUninitialize(unit);
    AudioComponentInstanceDispose(unit);
    unit = NULL;
    running = false;
}

bool pr_output_running(void) { return running; }
float pr_output_volume(void) { @autoreleasepool { return [AVAudioSession sharedInstance].outputVolume; } }

void pr_output_route(char *name, int len, double *hw, double *latency) {
    @autoreleasepool {
        AVAudioSession *s = [AVAudioSession sharedInstance];
        NSString *p = s.currentRoute.outputs.firstObject.portType ?: @"none";
        snprintf(name, len, "%s", p.UTF8String);
        if (hw) *hw = s.sampleRate;
        if (latency) *latency = (s.outputLatency + s.IOBufferDuration) * 1000;
    }
}

void pr_output_watch(void (*event)(int)) {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    NSOperationQueue *q = [NSOperationQueue mainQueue];
    [nc addObserverForName:AVAudioSessionInterruptionNotification object:nil queue:q usingBlock:^(NSNotification *n) {
        event([n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeBegan ? PR_OUTPUT_LOST : PR_OUTPUT_BACK);
    }];
    [nc addObserverForName:AVAudioSessionMediaServicesWereResetNotification object:nil queue:q usingBlock:^(NSNotification *n) { (void)n; event(PR_OUTPUT_BACK); }];
    [nc addObserverForName:AVAudioSessionRouteChangeNotification object:nil queue:q usingBlock:^(NSNotification *n) {
        if ([n.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] == AVAudioSessionRouteChangeReasonOldDeviceUnavailable) event(PR_OUTPUT_UNPLUGGED);
    }];
}
