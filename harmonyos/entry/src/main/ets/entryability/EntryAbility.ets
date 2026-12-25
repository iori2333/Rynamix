import { abilityAccessCtrl, bundleManager, UIAbility } from '@kit.AbilityKit';
import { fileIo, picker } from '@kit.CoreFileKit';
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
    game.registerFilePicker((requestId: number): void => {
      this.pickZipFiles(requestId);
    });
  }

  onBackPressed(): boolean {
    return true;
  }

  private static archiveFileName(uri: string, fallbackIndex: number): string {
    let tail = uri;
    const query = tail.indexOf('?');
    if (query >= 0) {
      tail = tail.substring(0, query);
    }
    const slash = tail.lastIndexOf('/');
    if (slash >= 0) {
      tail = tail.substring(slash + 1);
    }
    try {
      tail = decodeURIComponent(tail);
    } catch (error) {
    }
    const sanitized = tail.replace(/[\\/:*?"<>|\x00-\x1f]/g, '_').trim();
    if (!sanitized || sanitized === '.' || sanitized === '..') {
      return `archive-${fallbackIndex}.zip`;
    }
    return sanitized;
  }

  private async pickZipFiles(requestId: number): Promise<void> {
    try {
      const context = this.context;
      const options = new picker.DocumentSelectOptions();
      options.fileSuffixFilters = ['ZIP|.zip'];
      options.maxSelectNumber = 500;
      const uris = await new picker.DocumentViewPicker(context).select(options);
      if (!uris || uris.length === 0) {
        game.notifyFilePickerResult(requestId, [], '');
        return;
      }
      const rootDirectory = `${context.cacheDir}/rynamix-import`;
      try {
        fileIo.mkdirSync(rootDirectory, true);
      } catch (error) {
      }
      try {
        for (const name of fileIo.listFileSync(rootDirectory)) {
          const entryPath = `${rootDirectory}/${name}`;
          try {
            fileIo.rmdirSync(entryPath);
          } catch (error) {
            try {
              fileIo.unlinkSync(entryPath);
            } catch (ignored) {
            }
          }
        }
      } catch (error) {
      }
      const files: string[] = [];
      for (let i = 0; i < uris.length; i++) {
        const fileDir = `${rootDirectory}/${requestId}/${i}`;
        fileIo.mkdirSync(fileDir, true);
        const fileName = EntryAbility.archiveFileName(uris[i], i);
        const destination = `${fileDir}/${fileName}`;
        const source = await fileIo.open(uris[i], fileIo.OpenMode.READ_ONLY);
        try {
          await fileIo.copyFile(source.fd, destination);
        } finally {
          await fileIo.close(source);
        }
        files.push(destination);
      }
      game.notifyFilePickerResult(requestId, files, '');
    } catch (error) {
      game.notifyFilePickerResult(requestId, [], String(error));
    }
  }
}
