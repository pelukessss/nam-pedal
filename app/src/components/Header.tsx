import type { EmbeddedUser } from '../types';
import { Tone3000Logo } from './Brand';
import { CrossOriginImage } from './CrossOriginImage';

interface Props {
  user: EmbeddedUser | null;
}

export function Header({ user }: Props) {
  return (
    <header className="header">
      <div className="header-brand">
        <span className="header-title">PEDALE NAM</span>
        <span className="header-sub">LIBRERIA E PRESET</span>
      </div>
      <div className="header-right">
        {user && (
          <>
            {user.avatar_url && <CrossOriginImage src={user.avatar_url} alt="" className="avatar" />}
            <span className="muted">@{user.username}</span>
          </>
        )}
        <span className="header-powered">
          <Tone3000Logo />
        </span>
      </div>
    </header>
  );
}
