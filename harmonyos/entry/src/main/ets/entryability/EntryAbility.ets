import { abilityAccessCtrl, bundleManager, UIAbility } from '@kit.AbilityKit';
import { i18n } from '@kit.LocalizationKit';
import { inputMethod } from '@kit.IMEKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import pointer from '@ohos.multimodalInput.pointer';
import sdl from 'libSDL3.so';
import game from 'libmain.so';

export default class EntryAbility extends UIAbility {
  onCreate(): void {
    try {
      const bundle = bundleManager.getBundleInfoForSelfSync(bundleManager.BundleFlag.GET_BUNDLE_INFO_DEFAULT);
      game.initializeGamePerformance(bundle.name, bundle.versionName);
    } catch (error) {
      hilog.warn(0, 'Rynamix', 'Unable to initialize Game Service Kit: %{public}s', String(error));
    }
    // SDL installs the window-stage and lifecycle callbacks on this ability.
    try {
      sdl.provideArkTSObjects(this, abilityAccessCtrl.createAtManager(), i18n.System,
        pointer.setPointerVisibleSync, inputMethod.getController());
    } catch (error) {
      hilog.error(0, 'Rynamix', 'SDL initialization failed: %{public}s', String(error));
    }
  }
}
