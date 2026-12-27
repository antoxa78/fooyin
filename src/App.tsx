import { useState, useEffect, useRef, useCallback } from "react";
import PlayControls from "./components/PlayControls";
import VuMeter from "./components/VuMeter";
import MenuBar from "./components/MenuBar";

interface Track {
  title: string;
  artist: string;
  duration: number;
  fileUrl?: string;
  fileName?: string;
}

interface LibraryNode {
  name: string;
  type: "folder" | "track";
  children?: LibraryNode[];
  trackIndex?: number;
}

const defaultPlaylist: Track[] = [
  { title: "Midnight Groove", artist: "The Analog Collective", duration: 245 },
  { title: "Electric Dreams", artist: "Synthwave Riders", duration: 198 },
  { title: "Velvet Thunder", artist: "Bass Horizon", duration: 312 },
  { title: "Crystal Cascade", artist: "Ambient Shores", duration: 267 },
  { title: "Neon Pulse", artist: "Digital Frontier", duration: 184 },
  { title: "Ocean Drift", artist: "Chill Mechanics", duration: 290 },
];

function buildLibraryTree(playlist: Track[]): LibraryNode[] {
  // Group tracks by artist
  const artistMap = new Map<string, LibraryNode[]>();
  playlist.forEach((track, idx) => {
    const artist = track.artist || "Unknown Artist";
    if (!artistMap.has(artist)) {
      artistMap.set(artist, []);
    }
    artistMap.get(artist)!.push({
      name: track.title,
      type: "track",
      trackIndex: idx,
    });
  });

  const nodes: LibraryNode[] = [];
  artistMap.forEach((tracks, artist) => {
    nodes.push({
      name: artist,
      type: "folder",
      children: tracks,
    });
  });

  return nodes;
}

function LibraryTreePanel({
  library,
  onSelectTrack,
  currentTrackIndex,
}: {
  library: LibraryNode[];
  onSelectTrack: (index: number) => void;
  currentTrackIndex: number;
}) {
  const [expandedFolders, setExpandedFolders] = useState<Set<string>>(new Set());

  const toggleFolder = (name: string) => {
    setExpandedFolders((prev) => {
      const next = new Set(prev);
      if (next.has(name)) {
        next.delete(name);
      } else {
        next.add(name);
      }
      return next;
    });
  };

  return (
    <div className="flex flex-col h-full">
      <div className="flex items-center gap-2 px-3 py-2 border-b border-gray-700/30">
        <svg width="12" height="12" viewBox="0 0 24 24" fill="none" stroke="#888" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
          <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z" />
        </svg>
        <span className="text-[10px] text-gray-500 uppercase tracking-wider font-semibold">Library</span>
      </div>
      <div className="flex-1 overflow-y-auto py-1 px-1">
        {library.map((node) => (
          <div key={node.name}>
            {/* Folder */}
            <button
              onClick={() => toggleFolder(node.name)}
              className="w-full flex items-center gap-1.5 px-2 py-1 text-xs text-gray-300 hover:bg-gray-800/60 rounded transition-colors text-left"
            >
              <svg
                width="10"
                height="10"
                viewBox="0 0 24 24"
                fill="none"
                stroke="currentColor"
                strokeWidth="2"
                strokeLinecap="round"
                strokeLinejoin="round"
                className={`text-gray-500 transition-transform ${expandedFolders.has(node.name) ? "rotate-90" : ""}`}
              >
                <polyline points="9 18 15 12 9 6" />
              </svg>
              <svg width="12" height="12" viewBox="0 0 24 24" fill="none" stroke="#f59e0b" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
                {expandedFolders.has(node.name) ? (
                  <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z" />
                ) : (
                  <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z" />
                )}
              </svg>
              <span className="truncate">{node.name}</span>
              <span className="ml-auto text-[9px] text-gray-600">{node.children?.length || 0}</span>
            </button>

            {/* Children (tracks) */}
            {expandedFolders.has(node.name) && node.children && (
              <div className="ml-4 border-l border-gray-700/30 pl-1">
                {node.children.map((child) => (
                  <button
                    key={child.name}
                    onClick={() => child.trackIndex !== undefined && onSelectTrack(child.trackIndex)}
                    className={`w-full flex items-center gap-1.5 px-2 py-0.5 text-[11px] rounded transition-colors text-left ${
                      child.trackIndex === currentTrackIndex
                        ? "bg-green-600/20 text-green-400"
                        : "text-gray-400 hover:bg-gray-800/40 hover:text-gray-200"
                    }`}
                  >
                    <svg width="10" height="10" viewBox="0 0 24 24" fill="currentColor" className="text-gray-600 flex-shrink-0">
                      <path d="M9 18V5l12-2v13" />
                      <circle cx="6" cy="18" r="3" />
                      <circle cx="18" cy="16" r="3" />
                    </svg>
                    <span className="truncate">{child.name}</span>
                  </button>
                ))}
              </div>
            )}
          </div>
        ))}

        {library.length === 0 && (
          <div className="px-3 py-4 text-center text-[10px] text-gray-600">
            No tracks in library
          </div>
        )}
      </div>
    </div>
  );
}

export default function App() {
  const [isPlaying, setIsPlaying] = useState(false);
  const [playlist, setPlaylist] = useState<Track[]>(defaultPlaylist);
  const [currentTrackIndex, setCurrentTrackIndex] = useState(0);
  const [volume, setVolume] = useState(0.75);
  const [currentTime, setCurrentTime] = useState(0);
  const [notification, setNotification] = useState<string | null>(null);
  const [showLibraryTree, setShowLibraryTree] = useState(true);
  const intervalRef = useRef<ReturnType<typeof setInterval> | null>(null);

  const currentTrack = playlist[currentTrackIndex] || playlist[0];
  const libraryTree = buildLibraryTree(playlist);

  const showNotification = useCallback((msg: string) => {
    setNotification(msg);
    setTimeout(() => setNotification(null), 3000);
  }, []);

  const handleNext = useCallback(() => {
    setCurrentTrackIndex((prev) => (prev + 1) % playlist.length);
    setCurrentTime(0);
  }, [playlist.length]);

  useEffect(() => {
    if (isPlaying) {
      intervalRef.current = setInterval(() => {
        setCurrentTime((prev) => {
          if (prev >= currentTrack.duration) {
            handleNext();
            return 0;
          }
          return prev + 0.1;
        });
      }, 100);
    } else {
      if (intervalRef.current) {
        clearInterval(intervalRef.current);
      }
    }

    return () => {
      if (intervalRef.current) {
        clearInterval(intervalRef.current);
      }
    };
  }, [isPlaying, currentTrackIndex, currentTrack.duration, handleNext]);

  const handlePlayPause = () => {
    setIsPlaying(!isPlaying);
  };

  const handlePrevious = () => {
    if (currentTime > 3) {
      setCurrentTime(0);
    } else {
      setCurrentTrackIndex((prev) => (prev === 0 ? playlist.length - 1 : prev - 1));
      setCurrentTime(0);
    }
  };

  const handleSelectTrack = (index: number) => {
    setCurrentTrackIndex(index);
    setCurrentTime(0);
    setIsPlaying(true);
  };

  const handleToggleLibraryTree = useCallback(() => {
    setShowLibraryTree((prev) => {
      const next = !prev;
      setNotification(next ? "Layout: Default (with Library Tree)" : "Layout: Without Library Tree");
      setTimeout(() => setNotification(null), 2000);
      return next;
    });
  }, []);

  const loadAudioDuration = (file: File): Promise<number> => {
    return new Promise((resolve) => {
      const audio = new Audio();
      const url = URL.createObjectURL(file);
      audio.src = url;
      audio.addEventListener("loadedmetadata", () => {
        resolve(audio.duration || 0);
        URL.revokeObjectURL(url);
      });
      audio.addEventListener("error", () => {
        resolve(0);
        URL.revokeObjectURL(url);
      });
    });
  };

  const handleOpenFiles = async (files: File[]) => {
    const audioFiles = files.filter((f) =>
      f.type.startsWith("audio/") ||
      /\.(mp3|flac|wav|ogg|m4a|aac|wma|opus|ape|wv)$/i.test(f.name)
    );

    if (audioFiles.length === 0) {
      showNotification("No supported audio files found");
      return;
    }

    const newTracks: Track[] = [];
    for (const file of audioFiles) {
      const name = file.name.replace(/\.[^/.]+$/, "");
      const parts = name.split(" - ");
      const title = parts.length >= 2 ? parts.slice(1).join(" - ").trim() : name;
      const artist = parts.length >= 2 ? parts[0].trim() : "Unknown Artist";
      const duration = await loadAudioDuration(file);
      const fileUrl = URL.createObjectURL(file);
      newTracks.push({ title, artist, duration: duration || 180, fileUrl, fileName: file.name });
    }

    setPlaylist((prev) => [...prev, ...newTracks]);
    showNotification(`Added ${newTracks.length} file${newTracks.length > 1 ? "s" : ""} to playlist`);
  };

  const handleOpenFolder = async (files: File[]) => {
    const audioFiles = files.filter((f) =>
      f.type.startsWith("audio/") ||
      /\.(mp3|flac|wav|ogg|m4a|aac|wma|opus|ape|wv)$/i.test(f.name)
    );

    if (audioFiles.length === 0) {
      showNotification("No supported audio files found in folder");
      return;
    }

    const folderNames = new Set<string>();
    audioFiles.forEach((f) => {
      const path = (f as any).webkitRelativePath || f.name;
      const folder = path.split("/")[0];
      if (folder) folderNames.add(folder);
    });

    const newTracks: Track[] = [];
    for (const file of audioFiles) {
      const name = file.name.replace(/\.[^/.]+$/, "");
      const parts = name.split(" - ");
      const title = parts.length >= 2 ? parts.slice(1).join(" - ").trim() : name;
      const artist = parts.length >= 2 ? parts[0].trim() : "Unknown Artist";
      const duration = await loadAudioDuration(file);
      const fileUrl = URL.createObjectURL(file);
      newTracks.push({ title, artist, duration: duration || 180, fileUrl, fileName: file.name });
    }

    setPlaylist((prev) => [...prev, ...newTracks]);
    const folderName = Array.from(folderNames)[0] || "folder";
    showNotification(`Added ${newTracks.length} file${newTracks.length > 1 ? "s" : ""} from "${folderName}"`);
  };

  return (
    <div className="min-h-screen bg-gradient-to-b from-gray-900 via-gray-900 to-black flex items-center justify-center p-4">
      <div className={`w-full ${showLibraryTree ? "max-w-2xl" : "max-w-md"} transition-all duration-300`}>
        {/* Player container */}
        <div className="relative bg-gradient-to-b from-gray-800/80 to-gray-900/90 backdrop-blur-xl rounded-2xl border border-gray-700/50 shadow-2xl shadow-black/50 overflow-hidden">
          {/* Menu Bar */}
          <MenuBar
            onOpenFiles={handleOpenFiles}
            onOpenFolder={handleOpenFolder}
            showLibraryTree={showLibraryTree}
            onToggleLibraryTree={handleToggleLibraryTree}
          />

          {/* Notification toast */}
          {notification && (
            <div className="absolute top-12 left-1/2 -translate-x-1/2 z-50 bg-gray-800 border border-green-500/30 text-green-400 text-xs px-4 py-2 rounded-lg shadow-lg">
              {notification}
            </div>
          )}

          {/* Main content area with optional library tree */}
          <div className={`flex ${showLibraryTree ? "flex-row" : ""}`}>
            {/* Library Tree Panel */}
            {showLibraryTree && (
              <div className="w-48 flex-shrink-0 border-r border-gray-700/30 bg-gray-900/40 max-h-[600px] overflow-hidden">
                <LibraryTreePanel
                  library={libraryTree}
                  onSelectTrack={handleSelectTrack}
                  currentTrackIndex={currentTrackIndex}
                />
              </div>
            )}

            {/* Player content */}
            <div className="flex-1 min-w-0">
              {/* Header */}
              <div className="px-5 pt-4 pb-3">
                <div className="flex items-center justify-between">
              <div className="flex items-center gap-2">
                <div className="w-8 h-8 rounded-lg bg-gradient-to-br from-green-400 to-emerald-600 flex items-center justify-center">
                  <svg width="16" height="16" viewBox="0 0 24 24" fill="white">
                    <path d="M9 18V5l12-2v13" />
                    <circle cx="6" cy="18" r="3" />
                    <circle cx="18" cy="16" r="3" />
                  </svg>
                </div>
                <div className="flex flex-col">
                  <span className="text-sm font-bold text-white tracking-wide">fooyin</span>
                  <span className="text-[9px] text-gray-500 font-mono -mt-0.5">v0.17c</span>
                </div>
              </div>                  <div className="flex items-center gap-2">
                    <div className={`w-2 h-2 rounded-full ${isPlaying ? "bg-green-400 animate-pulse" : "bg-gray-600"}`} />
                    <span className="text-[10px] text-gray-500 uppercase tracking-wider">
                      {isPlaying ? "Playing" : "Paused"}
                    </span>
                  </div>
                </div>
              </div>

              {/* Album art placeholder */}
              <div className="px-5 pb-4">
                <div className="w-full aspect-square max-h-[160px] mx-auto rounded-xl bg-gradient-to-br from-gray-700 via-gray-800 to-gray-900 border border-gray-700/30 flex items-center justify-center overflow-hidden relative">
                  <div className="absolute inset-0 bg-gradient-to-br from-green-900/20 to-purple-900/20" />
                  <div className={`text-6xl ${isPlaying ? "animate-spin" : ""}`} style={{ animationDuration: "3s" }}>
                    💿
                  </div>
                  <div className="absolute bottom-2 left-2 right-2 text-center">
                    <div className="text-xs text-gray-400 font-mono">
                      {currentTrackIndex + 1} / {playlist.length}
                    </div>
                  </div>
                </div>
              </div>

              {/* Play Controls */}
              <div className="px-5 pb-4">
                <PlayControls
                  isPlaying={isPlaying}
                  onPlayPause={handlePlayPause}
                  onPrevious={handlePrevious}
                  onNext={handleNext}
                  volume={volume}
                  onVolumeChange={setVolume}
                  currentTime={currentTime}
                  duration={currentTrack.duration}
                  currentTrack={currentTrack.title}
                  artist={currentTrack.artist}
                />
              </div>

              {/* VU Meter - placed after play controls */}
              <div className="px-5 pb-5">
                <div className="flex items-center gap-2 mb-2">
                  <div className="flex-1 h-px bg-gradient-to-r from-transparent via-gray-700 to-transparent" />
                  <span className="text-[10px] text-gray-500 uppercase tracking-widest">VU Meter</span>
                  <div className="flex-1 h-px bg-gradient-to-r from-transparent via-gray-700 to-transparent" />
                </div>
                <div className="flex justify-center">
                  <VuMeter
                    isPlaying={isPlaying}
                    channels={2}
                    width={320}
                    height={100}
                  />
                </div>
              </div>

              {/* Playlist preview */}
              <div className="border-t border-gray-700/30 px-5 py-3">
                <div className="flex items-center justify-between mb-2">
                  <div className="text-[10px] text-gray-500 uppercase tracking-wider">Up Next</div>
                  <div className="text-[10px] text-gray-600 font-mono">{playlist.length} tracks</div>
                </div>
                <div className="space-y-1 max-h-[120px] overflow-y-auto">
                  {playlist
                    .slice(currentTrackIndex + 1, currentTrackIndex + 4)
                    .concat(playlist.slice(0, Math.max(0, 3 - (playlist.length - currentTrackIndex - 1))))
                    .slice(0, 3)
                    .map((track, idx) => (
                      <div
                        key={`${track.title}-${idx}`}
                        className="flex items-center justify-between py-1 px-2 rounded hover:bg-gray-800/50 transition-colors cursor-pointer"
                        onClick={() => {
                          const realIdx = (currentTrackIndex + idx + 1) % playlist.length;
                          handleSelectTrack(realIdx);
                        }}
                      >
                        <div className="flex items-center gap-2 min-w-0">
                          <span className="text-[10px] text-gray-600 font-mono w-4">
                            {(currentTrackIndex + idx + 2) > playlist.length
                              ? (currentTrackIndex + idx + 2) - playlist.length
                              : currentTrackIndex + idx + 2}
                          </span>
                          <div className="min-w-0">
                            <div className="text-xs text-gray-300 truncate">{track.title}</div>
                            <div className="text-[10px] text-gray-500 truncate">{track.artist}</div>
                          </div>
                        </div>
                        <span className="text-[10px] text-gray-600 font-mono">
                          {Math.floor(track.duration / 60)}:{(track.duration % 60).toString().padStart(2, "0")}
                        </span>
                      </div>
                    ))}
                </div>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
}
