import { window } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';

@Entry
@Component
struct Index {
  onPageShow(): void {
    const context = this.getUIContext().getHostContext();
    if (!context) {
      return;
    }
    window.getLastWindow(context).then(async mainWindow => {
      await mainWindow.setWindowKeepScreenOn(true);
      mainWindow.setWindowBackgroundColor('#000000');
      await mainWindow.setWindowLayoutFullScreen(true);
      await mainWindow.setWindowSystemBarEnable([]);
      await mainWindow.setSpecificSystemBarEnabled('navigationIndicator', false);
      await mainWindow.setWindowSystemBarProperties({
        statusBarColor: '#000000',
        statusBarContentColor: '#FFFFFF',
        navigationBarColor: '#000000',
        navigationBarContentColor: '#FFFFFF',
      });
    }).catch((error: Error) => {
      hilog.warn(0, 'Rynamix', 'Unable to configure the game window: %{public}s', String(error));
    });
  }

  build() {
    Stack() {
      XComponent({ id: 'SDL_XComponent', type: XComponentType.SURFACE, libraryname: 'SDL3' })
        .id('SDL_XComponent')
        .size({ width: '100%', height: '100%' })
    }
    .size({ width: '100%', height: '100%' })
    .backgroundColor(Color.Black)
  }
}
