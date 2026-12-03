#import "AMapObjCBridge.h"
#import <AMapFoundationKit/AMapFoundationKit.h>
#import <AMapNaviKit/AMapNaviKit.h>
#import <AMapSearchKit/AMapSearchKit.h>

@implementation MPPlaceItem
@end

@implementation MPAMapNaviSnapshot
- (instancetype)init {
    self = [super init];
    if (self) {
        _currentRoadName = @"";
        _nextRoadName = @"";
        _laneBackInfo = @"";
        _laneSelectInfo = @"";
    }
    return self;
}
@end

@interface MPAMapBridge () <
    AMapNaviDriveManagerDelegate,
    AMapNaviDriveDataRepresentable,
    AMapNaviCompositeManagerDelegate,
    AMapSearchDelegate>

@property (nonatomic, assign, readwrite) BOOL isConfigured;
@property (nonatomic, strong, nullable) AMapSearchAPI *searchAPI;
@property (nonatomic, strong, nullable) AMapNaviCompositeManager *compositeManager;
@property (nonatomic, strong) MPAMapNaviSnapshot *snapshot;
@property (nonatomic, assign) BOOL pendingEmulatorStart;
@property (nonatomic, assign) BOOL pendingDirectStart;
@property (nonatomic, assign) BOOL fallbackAttempted;
@property (nonatomic, assign) double lastDestLat;
@property (nonatomic, assign) double lastDestLon;
@property (nonatomic, copy, nullable) NSString *lastDestPoiId;
@property (nonatomic, assign) NSInteger lastTurnIconForChime;
@property (nonatomic, assign) NSInteger lastChimeDistBucket;
@end

@implementation MPAMapBridge

- (instancetype)init {
    self = [super init];
    if (self) {
        _snapshot = [[MPAMapNaviSnapshot alloc] init];
        _lastTurnIconForChime = -1;
        _lastChimeDistBucket = -1;
    }
    return self;
}

- (void)configureWithAPIKey:(NSString *)apiKey {
    NSString *trimmed = [apiKey stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (trimmed.length == 0) {
        self.isConfigured = NO;
        return;
    }

    // Mandatory AMap privacy compliance calls before instantiating any SDK manager
    [[AMapNaviManagerConfig sharedConfig] updatePrivacyShow:AMapPrivacyShowStatusDidShow
                                                privacyInfo:AMapPrivacyInfoStatusDidContain];
    [[AMapNaviManagerConfig sharedConfig] updatePrivacyAgree:AMapPrivacyAgreeStatusDidAgree];

    [MAMapView updatePrivacyShow:AMapPrivacyShowStatusDidShow
                     privacyInfo:AMapPrivacyInfoStatusDidContain];
    [MAMapView updatePrivacyAgree:AMapPrivacyAgreeStatusDidAgree];

    [AMapSearchAPI updatePrivacyShow:AMapPrivacyShowStatusDidShow
                         privacyInfo:AMapPrivacyInfoStatusDidContain];
    [AMapSearchAPI updatePrivacyAgree:AMapPrivacyAgreeStatusDidAgree];

    [AMapServices sharedServices].enableHTTPS = YES;
    [AMapServices sharedServices].apiKey = trimmed;

    self.searchAPI = [[AMapSearchAPI alloc] init];
    self.searchAPI.delegate = self;

    AMapNaviDriveManager *dm = [AMapNaviDriveManager sharedInstance];
    dm.delegate = self;
    dm.allowsBackgroundLocationUpdates = YES;
    dm.pausesLocationUpdatesAutomatically = NO;
    dm.isUseInternalTTS = YES;
    dm.updateCameraInfo = YES;
    dm.updateTrafficInfo = YES;
    [dm addDataRepresentative:self];

    self.isConfigured = YES;
}

- (AMapNaviVehicleInfo *)buildVehicleInfoForProfile:(MPAMapRouteProfile)profile
                                       licensePlate:(nullable NSString *)plate
                                       motorcycleCC:(NSInteger)cc {
    AMapNaviVehicleInfo *info = [[AMapNaviVehicleInfo alloc] init];
    BOOL isMoto = (profile == MPAMapRouteProfileMotorcycleAvoidHighway || profile == MPAMapRouteProfileMotorcycleDefault);
    info.type = isMoto ? 11 : 0;  // 11 = Motorcycle since AMapNavi 8.0.0
    if (isMoto) {
        info.motorcycleCC = (cc > 0) ? cc : 250;
    }
    if (plate.length > 0) {
        info.vehicleId = plate;
        info.isETARestriction = YES;
    }
    return info;
}

- (AMapNaviDrivingStrategy)strategyForProfile:(MPAMapRouteProfile)profile {
    switch (profile) {
        case MPAMapRouteProfileMotorcycleAvoidHighway:
            return AMapNaviMotorStrategyMultipleAvoidHighway;
        case MPAMapRouteProfileMotorcycleDefault:
            return AMapNaviMotorStrategyMultipleDefault;
        case MPAMapRouteProfileCarAvoidHighway:
            return AMapNaviDrivingStrategyMultipleAvoidHighway;
        case MPAMapRouteProfileCarDefault:
        default:
            return AMapNaviDrivingStrategyMultipleDefault;
    }
}

#pragma mark - Search

- (void)searchKeyword:(NSString *)keyword city:(nullable NSString *)city {
    if (!self.isConfigured || !self.searchAPI || keyword.length == 0) return;

    AMapPOIKeywordsSearchRequest *req = [[AMapPOIKeywordsSearchRequest alloc] init];
    req.keywords = keyword;
    if (city.length > 0) {
        req.city = city;
    }
    [self.searchAPI AMapPOIKeywordsSearch:req];
}

- (void)onPOISearchDone:(AMapPOISearchBaseRequest *)request response:(AMapPOISearchResponse *)response {
    NSMutableArray<MPPlaceItem *> *items = [NSMutableArray array];
    for (AMapPOI *poi in response.pois) {
        if (!poi.location) continue;
        MPPlaceItem *item = [[MPPlaceItem alloc] init];
        item.uid = poi.uid ?: @"";
        item.name = poi.name ?: @"";
        item.subtitle = poi.address.length > 0 ? poi.address : (poi.type ?: @"");
        item.latitude = poi.location.latitude;
        item.longitude = poi.location.longitude;
        [items addObject:item];
    }
    dispatch_async(dispatch_get_main_queue(), ^{
        [self.delegate amapBridgeDidUpdateSearchResults:items];
    });
}

- (void)AMapSearchRequest:(id)request didFailWithError:(NSError *)error {
    dispatch_async(dispatch_get_main_queue(), ^{
        NSString *msg = [NSString stringWithFormat:@"高德搜索失败 (code %ld): %@", (long)error.code, error.localizedDescription];
        [self.delegate amapBridgeDidReceiveStatusMessage:msg isError:YES];
    });
}

#pragma mark - Composite & Direct Navigation

- (void)presentCompositeNavigationToLatitude:(double)lat
                                   longitude:(double)lon
                                        name:(NSString *)name
                                       poiId:(nullable NSString *)poiId
                                     profile:(MPAMapRouteProfile)profile
                                licensePlate:(nullable NSString *)plate
                                motorcycleCC:(NSInteger)cc
                               fromPresenter:(UIViewController *)presenter {
    if (!self.isConfigured) {
        [self.delegate amapBridgeDidReceiveStatusMessage:@"请先在设置页填写高德 iOS API Key" isError:YES];
        return;
    }

    // Ensure our BLE representative stays attached to the shared AMapNaviDriveManager
    AMapNaviDriveManager *dm = [AMapNaviDriveManager sharedInstance];
    dm.allowsBackgroundLocationUpdates = YES;
    dm.pausesLocationUpdatesAutomatically = NO;
    [dm addDataRepresentative:self];

    self.compositeManager = [[AMapNaviCompositeManager alloc] init];
    self.compositeManager.delegate = self;

    AMapNaviCompositeUserConfig *config = [[AMapNaviCompositeUserConfig alloc] init];
    AMapNaviPoint *dest = [AMapNaviPoint locationWithLatitude:lat longitude:lon];
    [config setRoutePlanPOIType:AMapNaviRoutePlanPOITypeEnd
                       location:dest
                           name:name
                          POIId:poiId];
    [config setVehicleInfo:[self buildVehicleInfoForProfile:profile licensePlate:plate motorcycleCC:cc]];
    [config setDriveStrategy:[self strategyForProfile:profile]];
    [config setThemeType:AMapNaviCompositeThemeTypeDark];
    [config setMapViewModeType:AMapNaviViewMapModeTypeDayNightAuto];
    [config setShowNextRoadInfo:YES];
    [config setNeedDestoryDriveManagerInstanceWhenDismiss:NO];
    [config setPresenterViewController:presenter];

    self.snapshot = [[MPAMapNaviSnapshot alloc] init];
    self.lastTurnIconForChime = -1;
    self.lastChimeDistBucket = -1;

    dispatch_async(dispatch_get_main_queue(), ^{
        [self.compositeManager presentRoutePlanViewControllerWithOptions:config];
    });
}

- (void)startDirectNavigationToLatitude:(double)lat
                              longitude:(double)lon
                                  poiId:(nullable NSString *)poiId
                                profile:(MPAMapRouteProfile)profile
                           licensePlate:(nullable NSString *)plate
                           motorcycleCC:(NSInteger)cc
                               emulator:(BOOL)emulator {
    if (!self.isConfigured) {
        [self.delegate amapBridgeDidReceiveStatusMessage:@"请先在设置页填写高德 iOS API Key" isError:YES];
        return;
    }

    AMapNaviDriveManager *dm = [AMapNaviDriveManager sharedInstance];
    dm.delegate = self;
    [dm addDataRepresentative:self];
    [dm setVehicleInfo:[self buildVehicleInfoForProfile:profile licensePlate:plate motorcycleCC:cc]];

    self.pendingDirectStart = YES;
    self.pendingEmulatorStart = emulator;
    self.fallbackAttempted = NO;
    self.lastDestLat = lat;
    self.lastDestLon = lon;
    self.lastDestPoiId = poiId;
    self.snapshot = [[MPAMapNaviSnapshot alloc] init];
    self.lastTurnIconForChime = -1;
    self.lastChimeDistBucket = -1;

    AMapNaviPOIInfo *endPoi = [[AMapNaviPOIInfo alloc] init];
    endPoi.locPoint = [AMapNaviPoint locationWithLatitude:lat longitude:lon];
    if (poiId.length > 0) {
        endPoi.mid = poiId;
    }

    [self.delegate amapBridgeDidReceiveStatusMessage:@"正在通过高德算路..." isError:NO];
    BOOL started = [dm calculateDriveRouteWithStartPOIInfo:nil
                                                endPOIInfo:endPoi
                                               wayPOIInfos:nil
                                           drivingStrategy:[self strategyForProfile:profile]];
    if (!started) {
        [self.delegate amapBridgeDidReceiveStatusMessage:@"高德算路参数校验失败，请检查定位权限与 Key" isError:YES];
    }
}

- (void)stopNavigation {
    self.pendingDirectStart = NO;
    [[AMapNaviDriveManager sharedInstance] stopNavi];
    if (self.compositeManager) {
        [self.compositeManager dismissWithAnimated:YES];
    }
    self.snapshot.naviMode = AMapNaviModeNone;
    [self.delegate amapBridgeDidStopNavigation];
}

#pragma mark - Helper Emit

- (void)emitSnapshotWithChime:(BOOL)chime {
    MPAMapNaviSnapshot *copy = [[MPAMapNaviSnapshot alloc] init];
    copy.naviMode = self.snapshot.naviMode;
    copy.iconType = self.snapshot.iconType;
    copy.nextIconType = self.snapshot.nextIconType;
    copy.stepRemainDistM = self.snapshot.stepRemainDistM;
    copy.routeRemainDistM = self.snapshot.routeRemainDistM;
    copy.routeRemainTimeS = self.snapshot.routeRemainTimeS;
    copy.totalRouteDistM = self.snapshot.totalRouteDistM;
    copy.currentRoadName = self.snapshot.currentRoadName;
    copy.nextRoadName = self.snapshot.nextRoadName;
    copy.speedKmh = self.snapshot.speedKmh;
    copy.headingDeg = self.snapshot.headingDeg;
    copy.latitude = self.snapshot.latitude;
    copy.longitude = self.snapshot.longitude;
    copy.hasLocation = self.snapshot.hasLocation;
    copy.speedLimitKmh = self.snapshot.speedLimitKmh;
    copy.cameraType = self.snapshot.cameraType;
    copy.cameraDistM = self.snapshot.cameraDistM;
    copy.laneBackInfo = self.snapshot.laneBackInfo;
    copy.laneSelectInfo = self.snapshot.laneSelectInfo;
    copy.isNightMode = self.snapshot.isNightMode;
    copy.gpsWeak = self.snapshot.gpsWeak;
    copy.rerouting = self.snapshot.rerouting;
    copy.arrived = self.snapshot.arrived;

    dispatch_async(dispatch_get_main_queue(), ^{
        [self.delegate amapBridgeDidUpdateSnapshot:copy triggerChime:chime];
    });
}

#pragma mark - AMapNaviDriveDataRepresentable

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateNaviMode:(AMapNaviMode)naviMode {
    self.snapshot.naviMode = naviMode;
    if (naviMode == AMapNaviModeNone) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self.delegate amapBridgeDidStopNavigation];
        });
    } else {
        [self emitSnapshotWithChime:NO];
    }
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateNaviRoute:(nullable AMapNaviRoute *)naviRoute {
    if (!naviRoute) return;
    self.snapshot.totalRouteDistM = MAX(naviRoute.routeLength, (NSInteger)1);
    self.snapshot.rerouting = NO;

    NSMutableArray<CLLocation *> *coords = [NSMutableArray arrayWithCapacity:naviRoute.routeCoordinates.count];
    for (AMapNaviPoint *pt in naviRoute.routeCoordinates) {
        [coords addObject:[[CLLocation alloc] initWithLatitude:pt.latitude longitude:pt.longitude]];
    }
    dispatch_async(dispatch_get_main_queue(), ^{
        [self.delegate amapBridgeDidUpdateRouteCoordinates:coords];
    });
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateNaviInfo:(nullable AMapNaviInfo *)naviInfo {
    if (!naviInfo) return;
    self.snapshot.naviMode = naviInfo.naviMode;
    self.snapshot.iconType = naviInfo.iconType;
    self.snapshot.stepRemainDistM = naviInfo.segmentRemainDistance;
    self.snapshot.routeRemainDistM = naviInfo.routeRemainDistance;
    self.snapshot.routeRemainTimeS = naviInfo.routeRemainTime;
    self.snapshot.currentRoadName = naviInfo.currentRoadName ?: @"";
    self.snapshot.nextRoadName = naviInfo.nextRoadName ?: @"";
    self.snapshot.rerouting = NO;

    // Trigger subtle audio chime when approaching turn (<= 150m) on a new maneuver
    BOOL triggerChime = NO;
    NSInteger bucket = (naviInfo.segmentRemainDistance <= 80) ? 1 : ((naviInfo.segmentRemainDistance <= 200) ? 2 : 0);
    if (bucket > 0 && (naviInfo.iconType != self.lastTurnIconForChime || bucket != self.lastChimeDistBucket)) {
        if (naviInfo.iconType != AMapNaviIconTypeStraight && naviInfo.iconType != AMapNaviIconTypeNone) {
            triggerChime = YES;
        }
        self.lastTurnIconForChime = naviInfo.iconType;
        self.lastChimeDistBucket = bucket;
    }

    [self emitSnapshotWithChime:triggerChime];
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateNextTurnIconImage:(nullable UIImage *)turnIconImage nextTurnIconType:(AMapNaviIconType)turnIconType {
    self.snapshot.nextIconType = turnIconType;
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateNaviLocation:(nullable AMapNaviLocation *)naviLocation {
    if (!naviLocation) return;
    self.snapshot.speedKmh = MAX((NSInteger)0, naviLocation.speed);
    self.snapshot.headingDeg = naviLocation.heading;
    if (naviLocation.coordinate) {
        self.snapshot.latitude = naviLocation.coordinate.latitude;
        self.snapshot.longitude = naviLocation.coordinate.longitude;
        self.snapshot.hasLocation = YES;
    }
    [self emitSnapshotWithChime:NO];
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateCameraInfos:(nullable NSArray<AMapNaviCameraInfo *> *)cameraInfos {
    AMapNaviCameraInfo *nearest = cameraInfos.firstObject;
    if (nearest && nearest.distance >= 0 && nearest.distance <= 800) {
        self.snapshot.cameraType = nearest.cameraType;
        self.snapshot.cameraDistM = nearest.distance;
        if (nearest.cameraSpeed > 0) {
            self.snapshot.speedLimitKmh = nearest.cameraSpeed;
        }
    } else {
        self.snapshot.cameraType = -1;
        self.snapshot.cameraDistM = 0;
    }
    [self emitSnapshotWithChime:NO];
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager showLaneBackInfo:(NSString *)laneBackInfo laneSelectInfo:(NSString *)laneSelectInfo {
    self.snapshot.laneBackInfo = laneBackInfo ?: @"";
    self.snapshot.laneSelectInfo = laneSelectInfo ?: @"";
    [self emitSnapshotWithChime:NO];
}

- (void)driveManagerHideLaneInfo:(AMapNaviDriveManager *)driveManager {
    self.snapshot.laneBackInfo = @"";
    self.snapshot.laneSelectInfo = @"";
    [self emitSnapshotWithChime:NO];
}

#pragma mark - AMapNaviDriveManagerDelegate

- (void)driveManager:(AMapNaviDriveManager *)driveManager onCalculateRouteSuccessWithType:(AMapNaviRoutePlanType)type {
    [self driveManager:driveManager updateNaviRoute:driveManager.naviRoute];
    if (self.pendingDirectStart) {
        self.pendingDirectStart = NO;
        if (self.pendingEmulatorStart) {
            [driveManager setEmulatorNaviSpeed:55];
            [driveManager startEmulatorNavi];
            [self.delegate amapBridgeDidReceiveStatusMessage:@"高德模拟导航已启动并同步至圆屏" isError:NO];
        } else {
            [driveManager startGPSNavi];
            [self.delegate amapBridgeDidReceiveStatusMessage:@"高德实时导航已启动并同步至圆屏" isError:NO];
        }
    }
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager onCalculateRouteFailure:(NSError *)error routePlanType:(AMapNaviRoutePlanType)type {
    // Graceful automatic fallback: if motorcycle routing isn't commercially enabled on this key,
    // automatically retry once with standard car "Avoid Highway" strategy.
    if (self.pendingDirectStart && !self.fallbackAttempted) {
        self.fallbackAttempted = YES;
        [self.delegate amapBridgeDidReceiveStatusMessage:@"摩托车专享算路未开通，自动回退为避高速驾车算路..." isError:NO];
        AMapNaviVehicleInfo *car = [[AMapNaviVehicleInfo alloc] init];
        car.type = 0;
        [driveManager setVehicleInfo:car];

        AMapNaviPOIInfo *endPoi = [[AMapNaviPOIInfo alloc] init];
        endPoi.locPoint = [AMapNaviPoint locationWithLatitude:self.lastDestLat longitude:self.lastDestLon];
        if (self.lastDestPoiId.length > 0) endPoi.mid = self.lastDestPoiId;
        [driveManager calculateDriveRouteWithStartPOIInfo:nil
                                               endPOIInfo:endPoi
                                              wayPOIInfos:nil
                                          drivingStrategy:AMapNaviDrivingStrategyMultipleAvoidHighway];
        return;
    }

    self.pendingDirectStart = NO;
    dispatch_async(dispatch_get_main_queue(), ^{
        NSString *msg = [NSString stringWithFormat:@"高德算路失败 (code %ld): %@", (long)error.code, error.localizedDescription];
        [self.delegate amapBridgeDidReceiveStatusMessage:msg isError:YES];
    });
}

- (void)driveManagerNeedRecalculateRouteForYaw:(AMapNaviDriveManager *)driveManager {
    self.snapshot.rerouting = YES;
    [self emitSnapshotWithChime:YES];
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager updateGPSSignalStrength:(AMapNaviGPSSignalStrength)gpsSignalStrength {
    self.snapshot.gpsWeak = (gpsSignalStrength == AMapNaviGPSSignalStrengthWeak);
}

- (void)driveManager:(AMapNaviDriveManager *)manager onUpdateNaviSpeedLimitSection:(NSInteger)speed {
    self.snapshot.speedLimitKmh = MAX((NSInteger)0, speed);
    [self emitSnapshotWithChime:NO];
}

- (void)driveManagerOnArrivedDestination:(AMapNaviDriveManager *)driveManager {
    self.snapshot.arrived = YES;
    self.snapshot.iconType = AMapNaviIconTypeArrivedDestination;
    [self emitSnapshotWithChime:YES];
}

- (void)driveManagerDidEndEmulatorNavi:(AMapNaviDriveManager *)driveManager {
    self.snapshot.arrived = YES;
    self.snapshot.iconType = AMapNaviIconTypeArrivedDestination;
    [self emitSnapshotWithChime:YES];
}

- (void)driveManager:(AMapNaviDriveManager *)driveManager onNaviPlayRing:(AMapNaviRingType)ringType {
    if (ringType == AMapNaviRingTypeDing || ringType == AMapNaviRingTypeDong || ringType == AMapNaviRingTypeReroute) {
        [self emitSnapshotWithChime:YES];
    }
}

#pragma mark - AMapNaviCompositeManagerDelegate

- (void)compositeManager:(AMapNaviCompositeManager *)compositeManager didChangeDayNightType:(BOOL)showStandardNightType {
    self.snapshot.isNightMode = showStandardNightType;
    [self emitSnapshotWithChime:NO];
}

- (void)compositeManager:(AMapNaviCompositeManager *)compositeManager didBackwardAction:(AMapNaviCompositeVCBackwardActionType)backwardActionType {
    if (backwardActionType == AMapNaviCompositeVCBackwardActionTypeDismiss) {
        self.snapshot.naviMode = AMapNaviModeNone;
        [self.delegate amapBridgeDidStopNavigation];
    }
}

- (void)compositeManager:(AMapNaviCompositeManager *)compositeManager didArrivedDestination:(AMapNaviMode)naviMode {
    self.snapshot.arrived = YES;
    self.snapshot.iconType = AMapNaviIconTypeArrivedDestination;
    [self emitSnapshotWithChime:YES];
}

- (void)compositeManager:(AMapNaviCompositeManager *)compositeManager error:(NSError *)error {
    dispatch_async(dispatch_get_main_queue(), ^{
        NSString *msg = [NSString stringWithFormat:@"高德导航组件错误 (code %ld): %@", (long)error.code, error.localizedDescription];
        [self.delegate amapBridgeDidReceiveStatusMessage:msg isError:YES];
    });
}

@end
