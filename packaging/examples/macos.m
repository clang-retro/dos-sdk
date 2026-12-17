// macOS 11 and later: Objective-C with ARC, literals, blocks, Grand
// Central Dispatch and an @available check (the builtins of the macos11
// sysroot). Build it with --config=macos11.cfg -fobjc-arc -framework Foundation.
#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>

// Add the numbers of an array on a dispatch queue, then print the sum and
// whether the system is macOS 13 or later.
int main(void) {
  @autoreleasepool {
    NSArray *numbers = @[ @1, @2, @3, @4 ];
    NSDictionary *names = @{@"name" : @"smoke"};
    __block long sum = 0;
    dispatch_sync(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
      for (NSNumber *n in numbers)
        sum += [n longValue];
    });
    BOOL ventura = NO;
    if (@available(macOS 13, *))
      ventura = YES;
    NSLog(@"Hello from %@! sum %ld, macOS 13 or later: %d", names[@"name"], sum,
          (int)ventura);
  }
  return 0;
}
