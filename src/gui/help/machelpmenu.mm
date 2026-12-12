// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/help/machelpmenu.h"
#include "core/help/manualserver.h"

#include <QApplication>
#include <QMenu>
#include <QTimer>

#import <AppKit/AppKit.h>

@interface SpeedCrunchHelpSearch : NSObject <NSUserInterfaceItemSearching> {
    MacHelpMenu::OpenPage m_openPage;
    MacHelpMenu::ShowResults m_showResults;
}
- (instancetype)initWithOpenPage:(MacHelpMenu::OpenPage)openPage showResults:(MacHelpMenu::ShowResults)showResults;
@end

@implementation SpeedCrunchHelpSearch
- (instancetype)initWithOpenPage:(MacHelpMenu::OpenPage)openPage showResults:(MacHelpMenu::ShowResults)showResults
{
    self = [super init];
    if (self) {
        m_openPage = openPage;
        m_showResults = showResults;
    }
    return self;
}

- (void)searchForItemsWithSearchString:(NSString*)searchString
                          resultLimit:(NSInteger)resultLimit
                   matchedItemHandler:(void (^)(NSArray*))handler
{
    auto search = ^{
        const auto results = ManualServer::instance()->search(QString::fromNSString(searchString), resultLimit);
        NSMutableArray* items = [NSMutableArray arrayWithCapacity:results.size()];
        for (const auto& result : results) {
            NSArray* titles = result.title == result.page
                ? @[result.title.toNSString()]
                : @[result.page.toNSString(), result.title.toNSString()];
            [items addObject:@{@"titles": titles, @"url": result.url.toString(QUrl::FullyEncoded).toNSString()}];
        }
        handler(items);
    };
    // AppKit can ask for results on another thread. The manual uses Qt's main thread.
    if ([NSThread isMainThread]) {
        search();
    } else {
        CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, search);
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
}

- (NSArray<NSString*>*)localizedTitlesForItem:(id)item
{
    return item[@"titles"];
}

- (void)performActionForItem:(id)item
{
    dispatch_async(dispatch_get_main_queue(), ^{
        m_openPage(QUrl(QString::fromNSString(item[@"url"])));
    });
}

- (void)showAllHelpTopicsForSearchString:(NSString*)searchString
{
    dispatch_async(dispatch_get_main_queue(), ^{
        m_showResults(QString::fromNSString(searchString));
    });
}
@end

void MacHelpMenu::install(QMenu* menu, OpenPage openPage, ShowResults showResults)
{
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return;

    static SpeedCrunchHelpSearch* const search = [[SpeedCrunchHelpSearch alloc]
        initWithOpenPage:openPage showResults:showResults];
    [NSApp registerUserInterfaceItemSearchHandler:search];

    // Name the active Help menu explicitly so translated Qt titles work too.
    NSMenu* nativeMenu = menu->toNSMenu();
    const auto selectMenu = [nativeMenu]() {
        if (nativeMenu.supermenu != nil && nativeMenu.supermenu == NSApp.mainMenu
            && NSApp.helpMenu != nativeMenu)
            NSApp.helpMenu = nativeMenu;
    };
    QTimer::singleShot(0, menu, selectMenu);
    QObject::connect(qApp, &QGuiApplication::focusWindowChanged, menu, [menu, selectMenu]() {
        QTimer::singleShot(0, menu, selectMenu);
    });
    QObject::connect(menu, &QMenu::aboutToShow, menu, selectMenu);
    QObject::connect(menu, &QObject::destroyed, qApp, [nativeMenu]() {
        if (NSApp.helpMenu == nativeMenu)
            NSApp.helpMenu = nil;
    });
}
