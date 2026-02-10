#include "RomajiConverter.h"
#include "EmojiDB.h"

#import <InputMethodKit/InputMethodKit.h>
@interface IMKCandidates (Private)
- (void)handleKeyboardEvent:(NSEvent *)event;
@end
