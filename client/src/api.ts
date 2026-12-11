import type {
  Components,
  Comment,
  Degrees,
  FriendRequest,
  Leaderboard,
  Meta,
  Notification,
  Post,
  Profile,
  Suggestion,
  UserBrief,
} from './types';

const BASE = '/api/v1';

export class ApiError extends Error {
  status: number;
  field?: string;

  constructor(status: number, message: string, field?: string) {
    super(message);
    this.name = 'ApiError';
    this.status = status;
    this.field = field;
  }
}

export function errText(error: unknown): string {
  if (error instanceof ApiError) return error.message;
  if (error instanceof Error) return error.message;
  return 'Something went wrong.';
}

async function request<T>(path: string, init: RequestInit = {}): Promise<T> {
  const headers: Record<string, string> = {};
  if (init.body !== undefined) headers['Content-Type'] = 'application/json';

  const res = await fetch(BASE + path, {
    credentials: 'include',
    ...init,
    headers: { ...headers, ...(init.headers as Record<string, string> | undefined) },
  });

  const text = await res.text();
  let data: unknown = null;
  if (text) {
    try {
      data = JSON.parse(text);
    } catch {
      data = null;
    }
  }

  if (!res.ok) {
    const body = (data ?? {}) as { error?: string; field?: string };
    throw new ApiError(res.status, body.error || `Request failed (${res.status})`, body.field);
  }
  return data as T;
}

const q = (value: string) => encodeURIComponent(value);

/** Reads a picked file as a data URL and stores it in the core's media table. */
export async function uploadImage(file: File): Promise<number> {
  if (!file.type.startsWith('image/')) throw new Error('Please choose an image file.');
  if (file.size > 3_000_000) throw new Error('That image is larger than 3 MB.');

  const dataUrl = await new Promise<string>((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(String(reader.result));
    reader.onerror = () => reject(new Error('That file could not be read.'));
    reader.readAsDataURL(file);
  });

  const r = await request<{ id: number }>('/media', {
    method: 'POST',
    body: JSON.stringify({ dataUrl }),
  });
  return r.id;
}

export const mediaUrl = (id: number) => (id > 0 ? `${BASE}/media/${id}` : '');

export const api = {
  meta: () => request<Meta>('/meta'),

  signup: (handle: string, name: string, password: string, email: string) =>
    request<Profile>('/auth/signup', {
      method: 'POST',
      body: JSON.stringify({ handle, name, password, email }),
    }),
  login: (handle: string, password: string) =>
    request<Profile>('/auth/login', { method: 'POST', body: JSON.stringify({ handle, password }) }),
  logout: () => request<{ ok: boolean }>('/auth/logout', { method: 'POST' }),
  me: () => request<Profile>('/me'),
  updateMe: (payload: { name: string; bio: string; email: string; avatar?: number; cover?: number }) =>
    request<Profile>('/me', { method: 'PATCH', body: JSON.stringify(payload) }),
  changePassword: (current: string, next: string) =>
    request<{ ok: boolean }>('/me/password', {
      method: 'POST',
      body: JSON.stringify({ current, next }),
    }),

  feed: (limit = 20) => request<{ posts: Post[] }>(`/feed?limit=${limit}`),
  trending: (limit = 5) => request<{ posts: Post[] }>(`/posts/trending?limit=${limit}`),
  searchPosts: (term: string) =>
    request<{ comparisons: number; posts: Post[] }>(`/posts/search?q=${q(term)}`),
  createPost: (content: string, image = 0) =>
    request<{ post: Post }>('/posts', { method: 'POST', body: JSON.stringify({ content, image }) }),
  editPost: (id: number, content: string) =>
    request<{ post: Post }>(`/posts/${id}`, { method: 'PATCH', body: JSON.stringify({ content }) }),
  deletePost: (id: number) => request<{ ok: boolean }>(`/posts/${id}`, { method: 'DELETE' }),
  like: (id: number) => request<{ liked: boolean; likes: number }>(`/posts/${id}/like`, { method: 'POST' }),
  unlike: (id: number) =>
    request<{ liked: boolean; likes: number }>(`/posts/${id}/like`, { method: 'DELETE' }),
  comments: (id: number) => request<{ comments: Comment[] }>(`/posts/${id}/comments`),
  addComment: (id: number, text: string) =>
    request<{ comments: number; commentList: Comment[] }>(`/posts/${id}/comments`, {
      method: 'POST',
      body: JSON.stringify({ text }),
    }),
  deleteComment: (id: number) => request<{ ok: boolean }>(`/comments/${id}`, { method: 'DELETE' }),

  friends: () => request<{ friends: UserBrief[] }>('/friends'),
  suggestions: (limit = 6) => request<{ suggestions: Suggestion[] }>(`/friends/suggestions?limit=${limit}`),
  addFriend: (handle: string) =>
    request<{ ok: boolean; user: UserBrief | null }>(`/friends/${q(handle)}`, { method: 'POST' }),
  removeFriend: (handle: string) =>
    request<{ ok: boolean; user: UserBrief | null }>(`/friends/${q(handle)}`, { method: 'DELETE' }),

  friendRequests: () =>
    request<{ incoming: FriendRequest[]; outgoing: FriendRequest[] }>('/friend-requests'),
  sendRequest: (handle: string) =>
    request<{ ok: boolean; id: number }>('/friend-requests', {
      method: 'POST',
      body: JSON.stringify({ handle }),
    }),
  acceptRequest: (id: number) =>
    request<Profile>(`/friend-requests/${id}/accept`, { method: 'POST' }),
  rejectRequest: (id: number) =>
    request<{ ok: boolean }>(`/friend-requests/${id}/reject`, { method: 'POST' }),
  cancelRequest: (id: number) =>
    request<{ ok: boolean }>(`/friend-requests/${id}`, { method: 'DELETE' }),

  profile: (handle: string) => request<Profile>(`/users/${q(handle)}`),
  degrees: (from: string, to: string) => request<Degrees>(`/users/${q(from)}/degrees?to=${q(to)}`),
  searchUsers: (term: string) =>
    request<{ comparisons: number; users: UserBrief[] }>(`/users/search?q=${q(term)}`),
  autocomplete: (term: string) => request<{ users: UserBrief[] }>(`/users/autocomplete?q=${q(term)}`),
  popular: (limit = 5) => request<{ users: UserBrief[] }>(`/users/popular?limit=${limit}`),
  directory: () => request<{ users: UserBrief[] }>('/users/directory'),
  components: () => request<Components>('/graph/components'),

  leaderboardUsers: (order: 'asc' | 'desc') =>
    request<Leaderboard>(`/leaderboard/users?order=${order}`),
  leaderboardPosts: (order: 'asc' | 'desc') =>
    request<Leaderboard>(`/leaderboard/posts?order=${order}`),

  undo: () => request<{ ok: boolean; message: string; remaining: number }>('/undo', { method: 'POST' }),
  notifications: () => request<{ notifications: Notification[] }>('/notifications'),
};
