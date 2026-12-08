import { initializeApp } from "firebase/app";
import { 
  getAuth, 
  GoogleAuthProvider, 
  signInWithPopup, 
  signInWithEmailAndPassword, 
  createUserWithEmailAndPassword, 
  signOut, 
  onAuthStateChanged 
} from "firebase/auth";
import { 
  getFirestore, 
  collection, 
  doc, 
  setDoc, 
  updateDoc, 
  onSnapshot, 
  serverTimestamp, 
  query, 
  orderBy, 
  limit, 
  addDoc 
} from "firebase/firestore";

// Konfigurasi Web App Resmi dari Firebase Console
const firebaseConfig = {
  projectId: "sensor-lingkungan-perpustakaan",
  appId: "1:570104519400:web:882d1e0598af0d8d41075d",
  storageBucket: "sensor-lingkungan-perpustakaan.firebasestorage.app",
  apiKey: "AIzaSyB5Oq0o786mN7ZRLMVASgGifUIpWlf3qwQ",
  authDomain: "sensor-lingkungan-perpustakaan.firebaseapp.com",
  messagingSenderId: "570104519400",
  measurementId: "G-STW5HSLSEN"
};

// Inisialisasi Firebase App
const app = initializeApp(firebaseConfig);

// Inisialisasi Auth & Google Provider
const auth = getAuth(app);
const googleProvider = new GoogleAuthProvider();
googleProvider.setCustomParameters({ prompt: 'select_account' });

// Inisialisasi Cloud Firestore Database
const db = getFirestore(app);

export { 
  app, 
  auth, 
  googleProvider, 
  signInWithPopup, 
  signInWithEmailAndPassword, 
  createUserWithEmailAndPassword, 
  signOut, 
  onAuthStateChanged,
  db, 
  collection, 
  doc, 
  setDoc, 
  updateDoc, 
  onSnapshot, 
  serverTimestamp, 
  query, 
  orderBy, 
  limit, 
  addDoc 
};
