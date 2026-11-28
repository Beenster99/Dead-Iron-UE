/** The build stamp vite.config.ts bakes in (commit and date), 'dev' on the dev server. */
declare const __BUILD__: string;
export const APP_BUILD = typeof __BUILD__ === 'string' ? __BUILD__ : 'dev';
