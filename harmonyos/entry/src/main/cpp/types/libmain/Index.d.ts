export const initializeGamePerformance: (bundleName: string, version: string) => void;
export const registerFilePicker: (handler: (requestId: number) => void) => void;
export const notifyFilePickerResult: (requestId: number, files: string[], error: string) => void;
