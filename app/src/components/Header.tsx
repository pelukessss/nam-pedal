import { MonitorDown } from 'lucide-react';
import type { EmbeddedUser } from '../types';
import { useInstall } from '../lib/pwa';
import { Tone3000Logo } from './Brand';
import { CrossOriginImage } from './CrossOriginImage';

interface Props {
  user: EmbeddedUser | null;
  online: boolean;
}

export function Header({ user, online }: Props) {
  const install = useInstall();
  return (
    <header className="header">
      <div className="header-brand">
        <span className="header-title">PEDALE NAM</span>
        <span className="header-sub">LIBRERIA E PRESET</span>
      </div>
      <div className="header-right">
        {!online && <span className="badge">OFFLINE</span>}
        {install && (
          <button className="btn btn-small" onClick={install} title="Installa l'app sul computer: si apre anche senza rete">
            <MonitorDown size={14} />
            Installa app
          </button>
        )}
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
