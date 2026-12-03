#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <CoreLocation/CoreLocation.h>

NS_ASSUME_NONNULL_BEGIN

@interface MPPlaceItem : NSObject
@property (nonatomic, copy) NSString *uid;
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *subtitle;
@property (nonatomic, assign) double latitude;
@property (nonatomic, assign) double longitude;
@end

@interface MPAMapNaviSnapshot : NSObject
@property (nonatomic, assign) NSInteger naviMode;             // 0=none, 1=gps, 2=emulator
@property (nonatomic, assign) NSInteger iconType;             // AMapNaviIconType raw value
@property (nonatomic, assign) NSInteger nextIconType;
@property (nonatomic, assign) NSInteger stepRemainDistM;
@property (nonatomic, assign) NSInteger routeRemainDistM;
@property (nonatomic, assign) NSInteger routeRemainTimeS;
@property (nonatomic, assign) NSInteger totalRouteDistM;
@property (nonatomic, copy) NSString *currentRoadName;
@property (nonatomic, copy) NSString *nextRoadName;
@property (nonatomic, assign) double speedKmh;
@property (nonatomic, assign) double headingDeg;
@property (nonatomic, assign) double latitude;
@property (nonatomic, assign) double longitude;
@property (nonatomic, assign) BOOL hasLocation;
@property (nonatomic, assign) NSInteger speedLimitKmh;
@property (nonatomic, assign) NSInteger cameraType;
@property (nonatomic, assign) NSInteger cameraDistM;
@property (nonatomic, copy) NSString *laneBackInfo;
@property (nonatomic, copy) NSString *laneSelectInfo;
@property (nonatomic, assign) BOOL isNightMode;
@property (nonatomic, assign) BOOL gpsWeak;
@property (nonatomic, assign) BOOL rerouting;
@property (nonatomic, assign) BOOL arrived;
@end

@protocol MPAMapBridgeDelegate <NSObject>
- (void)amapBridgeDidUpdateSnapshot:(MPAMapNaviSnapshot *)snapshot triggerChime:(BOOL)triggerChime
    NS_SWIFT_NAME(amapBridgeDidUpdate(_:triggerChime:));
- (void)amapBridgeDidUpdateRouteCoordinates:(NSArray<CLLocation *> *)coordinates
    NS_SWIFT_NAME(amapBridgeDidUpdateRouteCoordinates(_:));
- (void)amapBridgeDidUpdateSearchResults:(NSArray<MPPlaceItem *> *)results
    NS_SWIFT_NAME(amapBridgeDidUpdateSearchResults(_:));
- (void)amapBridgeDidReceiveStatusMessage:(NSString *)message isError:(BOOL)isError
    NS_SWIFT_NAME(amapBridgeDidReceiveStatusMessage(_:isError:));
- (void)amapBridgeDidStopNavigation
    NS_SWIFT_NAME(amapBridgeDidStopNavigation());
@end

typedef NS_ENUM(NSInteger, MPAMapRouteProfile) {
    MPAMapRouteProfileMotorcycleAvoidHighway = 0,
    MPAMapRouteProfileMotorcycleDefault      = 1,
    MPAMapRouteProfileCarAvoidHighway        = 2,
    MPAMapRouteProfileCarDefault             = 3,
};

@interface MPAMapBridge : NSObject

@property (nonatomic, weak, nullable) id<MPAMapBridgeDelegate> delegate;
@property (nonatomic, assign, readonly) BOOL isConfigured;

/// Must be called after user accepts privacy compliance and provides a non-empty key.
- (void)configureWithAPIKey:(NSString *)apiKey
    NS_SWIFT_NAME(configure(withAPIKey:));

/// Search POI / input tips via AMapSearchAPI.
- (void)searchKeyword:(NSString *)keyword city:(nullable NSString *)city
    NS_SWIFT_NAME(searchKeyword(_:city:));

/// Launch AMap's full interactive Route Plan + Turn-by-Turn Composite UI while streaming BLE data.
- (void)presentCompositeNavigationToLatitude:(double)lat
                                   longitude:(double)lon
                                        name:(NSString *)name
                                       poiId:(nullable NSString *)poiId
                                     profile:(MPAMapRouteProfile)profile
                                licensePlate:(nullable NSString *)plate
                                motorcycleCC:(NSInteger)cc
                               fromPresenter:(UIViewController *)presenter
    NS_SWIFT_NAME(presentCompositeNavigation(toLatitude:longitude:name:poiId:profile:licensePlate:motorcycleCC:fromPresenter:));

/// Calculate route and start direct GPS or Emulator navigation using AMapNaviDriveManager.
- (void)startDirectNavigationToLatitude:(double)lat
                              longitude:(double)lon
                                  poiId:(nullable NSString *)poiId
                                profile:(MPAMapRouteProfile)profile
                           licensePlate:(nullable NSString *)plate
                           motorcycleCC:(NSInteger)cc
                               emulator:(BOOL)emulator
    NS_SWIFT_NAME(startDirectNavigation(toLatitude:longitude:poiId:profile:licensePlate:motorcycleCC:emulator:));

- (void)stopNavigation
    NS_SWIFT_NAME(stopNavigation());

@end

NS_ASSUME_NONNULL_END
