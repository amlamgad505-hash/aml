import type { UserBrief } from './types';

export interface PageProps {
  me: UserBrief;
  version: number;
  bump: () => void;
  navigate: (path: string) => void;
}
