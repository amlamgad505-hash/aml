// Shapes mirror exactly what the C++ core emits (cpp/core/service.hpp).

export interface UserBrief {
  id: number;
  handle: string;
  name: string;
  hue: number;
  friends: number;
  posts: number;
  bio: string;
  avatar: number;
  cover: number;
  isMe: boolean;
  isFriend: boolean;
  outgoing: boolean;
  incoming: boolean;
}

export interface Comment {
  id: number;
  text: string;
  at: number;
  mine: boolean;
  author: UserBrief;
}

export interface Post {
  id: number;
  content: string;
  at: number;
  edited: number;
  likes: number;
  comments: number;
  liked: boolean;
  mine: boolean;
  image: number;
  author: UserBrief;
  commentList?: Comment[];
}

export interface FriendRequest {
  id: number;
  at: number;
  user: UserBrief;
}

export interface Profile {
  user: UserBrief;
  joined: number;
  undoDepth: number;
  email: string;
  avatar: number;
  cover: number;
  friends: UserBrief[];
  posts: Post[];
  incomingRequests: FriendRequest[];
  outgoingRequests: FriendRequest[];
  connection?: { degree: number; path: string[] };
}

export interface Suggestion {
  mutual: number;
  user: UserBrief;
}

export interface Stats {
  users: number;
  friendships: number;
  posts: number;
  likes: number;
  comments: number;
  avgFriends: number;
}

export interface StructureInfo {
  name: string;
  feature: string;
  complexity: string;
}

export interface Meta {
  storage: string;
  signedIn: boolean;
  undoDepth: number;
  stats: Stats;
  structures: StructureInfo[];
}

export interface Notification {
  id?: number;
  type: number;
  text: string;
  post: number;
  at: number;
  actor: UserBrief;
}

export interface LeaderRow {
  score: number;
  user?: UserBrief;
  post?: Post;
}

export interface Leaderboard {
  passes: number;
  swaps: number;
  descending: boolean;
  rows: LeaderRow[];
}

export interface ComponentGroup {
  size: number;
  members: UserBrief[];
}

export interface Components {
  total: number;
  groups: ComponentGroup[];
}

export interface Degrees {
  connected: boolean;
  steps: number;
  path: string[];
}
