const money = new Intl.NumberFormat("en-IN", { style: "currency", currency: "INR", maximumFractionDigits: 0 });
const date = new Intl.DateTimeFormat("en-IN", { day: "2-digit", month: "short", hour: "2-digit", minute: "2-digit" });

export const rupees = (amount: number) => money.format(amount);
export const when = (seconds: number) => date.format(new Date(seconds * 1000));
export const percent = (ratio: number) => `${(ratio * 100).toFixed(ratio > 0 && ratio < 0.1 ? 1 : 0)}%`;
export const words = (snake: string) => snake.replace(/_/g, " ");
