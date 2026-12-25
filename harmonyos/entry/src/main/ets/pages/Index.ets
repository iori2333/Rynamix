import { window } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';

@Entry
@Component
struct Index {
  private mainWindow?: window.Window;
  private readonly onWindowEvent = (eventType: window.WindowEventType): void => {
    if (eventType === window.WindowEventType.WINDOW_SHOWN ||
      eventType === window.WindowEventType.WINDOW_ACTIVE) {
      if (this.mainWindow) {
        this.applyGameWindowState(this.mainWindow);
      }
    }
  };

  private applyGameWindowState(mainWindow: window.Window): void {
    void this.configureGameWindow(mainWindow);
  }

  private async configureGameWindow(mainWindow: window.Window): Promise<void> {
    try {
      await mainWindow.setWindowKeepScreenOn(true);
      mainWindow.setWindowBackgroundColor('#000000');
      await mainWindow.setWindowLayoutFullScreen(true);
      await mainWindow.setWindowSystemBarEnable([]);
      await mainWindow.setSpecificSystemBarEnabled('navigationIndicator', false);
      await mainWindow.setGestureBackEnabled(false);
      await mainWindow.setWindowSystemBarProperties({
        statusBarColor: '#000000',
        statusBarContentColor: '#FFFFFF',
        navigationBarColor: '#000000',
        navigationBarContentColor: '#FFFFFF',
      });
    } catch (error) {
      hilog.warn(0, 'Rynamix', 'Unable to configure the game window: %{public}s', String(error));
    }
  }

  onPageShow(): void {
    if (this.mainWindow) {
      this.applyGameWindowState(this.mainWindow);
      return;
    }
    const context = this.getUIContext().getHostContext();
    if (!context) {
      return;
    }
    window.getLastWindow(context).then((mainWindow: window.Window) => {
      this.mainWindow = mainWindow;
      try {
        mainWindow.on('windowEvent', this.onWindowEvent);
      } catch (error) {
        hilog.warn(0, 'Rynamix', 'Unable to subscribe to window events: %{public}s', String(error));
      }
      this.applyGameWindowState(mainWindow);
    }).catch((error: Error) => {
      hilog.warn(0, 'Rynamix', 'Unable to obtain the game window: %{public}s', String(error));
    });
  }

  aboutToDisappear(): void {
    if (this.mainWindow) {
      try {
        this.mainWindow.off('windowEvent', this.onWindowEvent);
      } catch (error) {
      }
      this.mainWindow = undefined;
    }
  }

  onBackPress(): boolean {
    return true;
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
